#include "dova/core/Display.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>

#include "dova/core/ArmorSets.h"
#include "dova/core/Category.h"

namespace dova::core
{
	namespace
	{
		// Biped slot bits (bit 0 = slot 30).
		constexpr std::uint32_t kSlotBody = 1u << 2;     // 32
		constexpr std::uint32_t kSlotShield = 1u << 9;   // 39
		// Head, hair, body, hands, forearms, feet, calves, circlet: what a mannequin shows.
		constexpr std::uint32_t kMannequinSlots = (1u << 0) | (1u << 1) | kSlotBody | (1u << 3) | (1u << 4) | (1u << 7) | (1u << 8) | (1u << 12);

		bool HasKeyword(const ItemInfo& a_item, std::string_view a_keyword)
		{
			return std::ranges::any_of(a_item.keywords, [&](const std::string& k) { return IEquals(k, a_keyword); });
		}

		bool IsShield(const ItemInfo& a_item)
		{
			return a_item.type == ItemType::Armor && (HasKeyword(a_item, "ArmorShield") || (a_item.armorSlots & kSlotShield) != 0);
		}

		// "only" counts for racks, bookshelves and mannequins without a chosen set (the set decides).
		bool OnlyApplies(const DisplaySpot& a_spot)
		{
			return a_spot.only && (a_spot.kind == DisplayKind::Rack || a_spot.kind == DisplayKind::Bookshelf ||
									  (a_spot.kind == DisplayKind::Mannequin && !a_spot.chosen && a_spot.set.empty()));
		}

		// Daedric artifacts first, then (books) skill books, then spell tomes, then value.
		double Score(const ItemInfo& a_item)
		{
			double tier = 0.0;
			if (a_item.type == ItemType::Book && a_item.bookTeaches) {
				tier = *a_item.bookTeaches == BookTeaches::Skill ? 2.0e6 : *a_item.bookTeaches == BookTeaches::Spell ? 1.0e6 : 0.0;
			}
			return static_cast<double>(a_item.value) + tier + (HasKeyword(a_item, "DaedricArtifact") ? 1.0e7 : 0.0);
		}

		class Planner
		{
		public:
			Planner(std::span<const DisplaySpot> a_spots, std::span<const DisplayStock> a_stocks, const std::set<FormRef>& a_shown) :
				_spots(a_spots),
				_stocks(a_stocks),
				_used(a_shown)
			{
				_left.reserve(a_stocks.size());
				for (const auto& s : a_stocks) {
					_left.push_back(s.item.form.IsValid() && SortPlanner::CanMove(s.item) ? std::min(s.available, s.item.count) : 0);
				}
				_start = _left;
				for (const auto& spot : a_spots) {
					if (spot.kind == DisplayKind::Item || spot.kind == DisplayKind::Case) {
						_reserved.insert(spot.items.begin(), spot.items.end());
						for (const auto& form : spot.items) {  // what it still waits for (a filled plaque waits for nothing)
							if (spot.kind == DisplayKind::Case ? std::ranges::find(spot.holds, form) == spot.holds.end() : !spot.full) {
								_waiting.insert(form);
							}
						}
					} else if (OnlyApplies(spot)) {
						_onlyFor.insert(spot.items.begin(), spot.items.end());  // kept for the racks / mannequins made for them
					}
				}
			}

			std::vector<DisplayAssignment> Run()
			{
				Pass(DisplayKind::Item, [&](std::size_t i) { FillItem(i); });
				Pass(DisplayKind::Case, [&](std::size_t i) { FillCase(i); });
				for (std::size_t i = 0; i < _spots.size(); ++i) {  // chosen sets first: their pieces wait for them
					if (_spots[i].kind != DisplayKind::Mannequin || _spots[i].reserveOnly) {
						continue;
					}
					if (_spots[i].chosen || !_spots[i].set.empty()) {
						FillMannequinSet(i, _spots[i].set);
					} else if (_spots[i].only) {
						FillMannequinSet(i, _spots[i].items);  // "only": its items are the set it wears
					}
				}
				// Racks, mannequins on Auto and bookshelves: first each leaves an item to a display of its kind that claims it
				// more specifically (Outclaimed, DESIGN §7.4) and could still take it, then the room left takes what is left.
				for (const bool defer : { true, false }) {
					Pass(DisplayKind::Mannequin, [&](std::size_t i) {
						if (AutoMannequin(_spots[i]) && !_filled.contains(i)) {
							FillMannequin(i, defer);
						}
					});
				}
				for (const bool defer : { true, false }) {
					for (const auto rack : { RackType::Shield, RackType::Dagger, RackType::NoDaggerOrBow, RackType::LargeCase, RackType::Any }) {
						for (std::size_t i = 0; i < _spots.size(); ++i) {
							if (_spots[i].kind == DisplayKind::Rack && _spots[i].rack == rack && !_spots[i].full && !_spots[i].reserveOnly &&
								!_filled.contains(i)) {
								FillRack(i, defer);
							}
						}
					}
				}
				FillBookshelves();
				return std::move(_out);
			}

		private:
			template <class F>
			void Pass(DisplayKind a_kind, F&& a_fill)
			{
				for (std::size_t i = 0; i < _spots.size(); ++i) {
					if (_spots[i].kind == a_kind && !_spots[i].reserveOnly && (a_kind == DisplayKind::Case || !_spots[i].full)) {
						a_fill(i);
					}
				}
			}

			static bool Preferred(const DisplaySpot& a_spot, const ItemInfo& a_item)
			{
				return std::ranges::find(a_spot.items, a_item.form) != a_spot.items.end();
			}

			// Better candidate for a display: preferred, non-plaqueOnly (inventory/storage before pulling off a shelf),
			// artifact / value, the player's copy, input order.
			bool Better(const DisplaySpot& a_spot, std::size_t a_lhs, std::size_t a_rhs) const
			{
				const auto& l = _stocks[a_lhs];
				const auto& r = _stocks[a_rhs];
				if (const bool lp = Preferred(a_spot, l.item), rp = Preferred(a_spot, r.item); lp != rp) {
					return lp;
				}
				if (l.plaqueOnly != r.plaqueOnly) {
					return !l.plaqueOnly;
				}
				if (const auto ls = Score(l.item), rs = Score(r.item); ls != rs) {
					return ls > rs;
				}
				if (l.from.IsPlayer() != r.from.IsPlayer()) {
					return l.from.IsPlayer();
				}
				return a_lhs < a_rhs;
			}

			// A copy of `a_form` is on this shelf, or goes up on it in this plan.
			bool OnShelf(const DisplaySpot& a_spot, const FormRef& a_form) const
			{
				const auto i = static_cast<std::size_t>(&a_spot - _spots.data());
				return std::ranges::find(a_spot.holds, a_form) != a_spot.holds.end() || _shelved.contains({ i, a_form });
			}

			static bool AutoMannequin(const DisplaySpot& a_spot)
			{
				return a_spot.kind == DisplayKind::Mannequin && !a_spot.chosen && a_spot.set.empty() && !a_spot.only;
			}

			// How specifically a display claims an item (DESIGN §7.4, core::BindingClaim): its own items, then a player
			// filter, then the deepest category, then broader groups, then "*"; a display without categories takes anything
			// (Open). nullopt: its categories don't take it.
			std::optional<Claim> ClaimOn(const DisplaySpot& a_spot, std::size_t a_stock) const
			{
				return BindingClaim(a_spot.categories, a_spot.items, _stocks[a_stock].item.form, _stocks[a_stock].categories, true);
			}

			// Display `a_other` still has room this plan and would take the item as `a_spot`'s kind takes it.
			bool CouldTake(std::size_t a_other, std::size_t a_stock) const
			{
				const auto& other = _spots[a_other];
				const auto& item = _stocks[a_stock].item;
				if (other.reserveOnly || !Free(a_stock, other)) {
					return false;
				}
				switch (other.kind) {
				case DisplayKind::Rack:
					return !other.full && !_filled.contains(a_other) && RackTakes(other.rack, item, other.crossbows) && Allowed(other, a_stock) &&
					       std::ranges::find(other.refuses, item.form) == other.refuses.end();
				case DisplayKind::Mannequin:
					return AutoMannequin(other) && !other.full && !_filled.contains(a_other) && MannequinTakes(item) && Allowed(other, a_stock);
				case DisplayKind::Bookshelf:
					{
						const auto it = std::ranges::find(_shelves, a_other, &std::pair<std::size_t, std::int32_t>::first);
						return it != _shelves.end() && it->second > 0 && BookshelfTakes(item) && ShelfSkips(other, a_stock).empty();
					}
				default:
					return false;
				}
			}

			// Another display of the same kind that could still take the item claims it more specifically: it gets the item
			// first (a Swords rack over a rack for any weapon, a rack made for the sword over a Blades filter's rack).
			bool Outclaimed(std::size_t a_spot, std::size_t a_stock) const
			{
				const auto&          spot = _spots[a_spot];
				std::optional<Claim> mine;
				bool                 known = false;
				for (std::size_t j = 0; j < _spots.size(); ++j) {
					if (j == a_spot || _spots[j].kind != spot.kind || (_spots[j].categories.empty() && _spots[j].items.empty())) {
						continue;  // a display with neither claims nothing above Open
					}
					if (!CouldTake(j, a_stock)) {
						continue;
					}
					if (!known) {
						mine = ClaimOn(spot, a_stock);
						known = true;
					}
					if (const auto theirs = ClaimOn(_spots[j], a_stock); theirs && (!mine || *theirs > *mine)) {
						return true;
					}
				}
				return false;
			}

			void Take(std::size_t a_spot, std::size_t a_stock)
			{
				--_left[a_stock];
				_filled.insert(a_spot);
				_used.insert(_stocks[a_stock].item.form);
				if (_spots[a_spot].kind == DisplayKind::Bookshelf) {
					_shelved.insert({ a_spot, _stocks[a_stock].item.form });
				}
				_out.push_back(DisplayAssignment{ a_spot, a_stock, 1 });
			}

			void FillItem(std::size_t a_spot)
			{
				const auto&                spot = _spots[a_spot];
				std::optional<std::size_t> best;
				for (std::size_t s = 0; s < _stocks.size(); ++s) {
					const auto& item = _stocks[s].item;
					if (_left[s] <= 0 || item.customized || !Preferred(spot, item)) {
						continue;
					}
					if (!best || Better(spot, s, *best)) {
						best = s;
					}
				}
				if (best) {
					Take(a_spot, *best);
				}
			}

			void FillCase(std::size_t a_spot)
			{
				const auto& spot = _spots[a_spot];
				for (const auto& form : spot.items) {
					if (_used.contains(form) || std::ranges::find(spot.holds, form) != spot.holds.end()) {
						continue;
					}
					std::optional<std::size_t> best;
					for (std::size_t s = 0; s < _stocks.size(); ++s) {
						if (_left[s] > 0 && _stocks[s].item.form == form && (!best || Better(spot, s, *best))) {
							best = s;
						}
					}
					if (best) {
						Take(a_spot, *best);
					}
				}
			}

			// A rack or mannequin with categories takes only items in one of them.
			bool Allowed(const DisplaySpot& a_spot, std::size_t a_stock) const
			{
				if (a_spot.categories.empty()) {
					return true;
				}
				return std::ranges::any_of(a_spot.categories, [&](const std::string& p) {
					return std::ranges::any_of(_stocks[a_stock].categories, [&](const std::string& id) { return CategoryPatternMatches(p, id); });
				});
			}

			// Not taken yet, not reserved for a plaque or case (unless explicitly chosen for this mannequin), and
			// not kept for another display's "only" items. A bookshelf goes by its script, which takes any book: a
			// title shown elsewhere in the home is no reason (ShelfCandidates puts those last), only a copy on this
			// very shelf, and only a plaque or case still waiting for the book keeps it.
			bool Free(std::size_t a_stock, const DisplaySpot& a_spot) const
			{
				const auto& item = _stocks[a_stock].item;
				if (_left[a_stock] <= 0) {
					return false;
				}
				if (_stocks[a_stock].plaqueOnly && a_spot.kind != DisplayKind::Item && a_spot.kind != DisplayKind::Case) {
					return false;
				}
				if (a_spot.kind == DisplayKind::Bookshelf) {
					if (OnShelf(a_spot, item.form) || _waiting.contains(item.form)) {
						return false;
					}
					return OnlyApplies(a_spot) ? Preferred(a_spot, item) : !_onlyFor.contains(item.form);
				}
				if (_used.contains(item.form)) {
					return false;
				}
				const bool explicitMannequin = a_spot.kind == DisplayKind::Mannequin && (a_spot.chosen || !a_spot.set.empty() || OnlyApplies(a_spot));
				if (_reserved.contains(item.form) && !explicitMannequin) {
					return false;
				}
				if (OnlyApplies(a_spot)) {
					return Preferred(a_spot, item);  // its own items, nothing else
				}
				return !_onlyFor.contains(item.form);
			}

			// Free armor this mannequin may wear (`a_only`: pieces of its chosen set, which overrides categories), best first.
			std::vector<std::size_t> MannequinCandidates(const DisplaySpot& a_spot, const std::vector<FormRef>* a_only, bool a_defer = false) const
			{
				std::vector<std::size_t> out;
				const auto               index = static_cast<std::size_t>(&a_spot - _spots.data());
				for (std::size_t s = 0; s < _stocks.size(); ++s) {
					const auto& item = _stocks[s].item;
					if (Free(s, a_spot) && MannequinTakes(item) && (a_only ? std::ranges::find(*a_only, item.form) != a_only->end() : Allowed(a_spot, s)) &&
						!(a_defer && Outclaimed(index, s))) {
						out.push_back(s);
					}
				}
				std::ranges::stable_sort(out, [&](std::size_t a_lhs, std::size_t a_rhs) { return Better(a_spot, a_lhs, a_rhs); });
				return out;
			}

			// Candidate sets: the preferred items, if any are here; else the armor sets among the candidates
			// (GroupArmorPieces). The one with a body piece covering the most slot groups wins, then value.
			void FillMannequin(std::size_t a_spot, bool a_defer)
			{
				const auto&             spot = _spots[a_spot];
				const auto              candidates = MannequinCandidates(spot, nullptr, a_defer);
				std::vector<ArmorPiece> pieces;
				pieces.reserve(candidates.size());
				std::vector<std::size_t> preferred;
				for (std::size_t k = 0; k < candidates.size(); ++k) {
					pieces.push_back(ArmorPieceOf(_stocks[candidates[k]].item));
					if (Preferred(spot, _stocks[candidates[k]].item)) {
						preferred.push_back(k);
					}
				}
				// Members come in candidate order, so best first.
				const auto sets = preferred.empty() ? GroupArmorPieces(pieces) : std::vector<std::vector<std::size_t>>{ preferred };

				std::vector<std::size_t> bestPick;
				int                      bestGroups = -1;
				double                   bestValue = -1.0;
				for (const auto& members : sets) {
					auto pick = PickOutfit(pieces, members, 0, true);
					if (pick.empty()) {
						continue;  // no body piece: not a set
					}
					std::uint32_t slots = 0;
					double        value = 0.0;
					for (const auto k : pick) {
						slots |= pieces[k].slots;
						value += Score(_stocks[candidates[k]].item);
					}
					const int groups = SlotGroupCount(slots);
					if (groups > bestGroups || (groups == bestGroups && value > bestValue)) {
						bestGroups = groups;
						bestValue = value;
						bestPick = std::move(pick);
					}
				}
				for (const auto k : bestPick) {
					Take(a_spot, candidates[k]);
				}
			}

			// A chosen set (or the items of an "only" mannequin): only its pieces, on the slots it leaves free;
			// nothing while it wears anything else (or what it wears is unknown).
			void FillMannequinSet(std::size_t a_spot, const std::vector<FormRef>& a_pieces)
			{
				const auto& spot = _spots[a_spot];
				const auto  inSet = [&](const FormRef& a_form) { return std::ranges::find(a_pieces, a_form) != a_pieces.end(); };
				if ((spot.full && spot.holds.empty()) || !std::ranges::all_of(spot.holds, inSet)) {
					return;
				}
				const auto              candidates = MannequinCandidates(spot, &a_pieces);
				std::vector<ArmorPiece> pieces;
				std::vector<std::size_t> order;
				for (std::size_t k = 0; k < candidates.size(); ++k) {
					pieces.push_back(ArmorPieceOf(_stocks[candidates[k]].item));
					order.push_back(k);
				}
				for (const auto k : PickOutfit(pieces, order, spot.worn, false)) {
					Take(a_spot, candidates[k]);
				}
			}

			void FillRack(std::size_t a_spot, bool a_defer)
			{
				const auto&                spot = _spots[a_spot];
				std::optional<std::size_t> best;
				for (std::size_t s = 0; s < _stocks.size(); ++s) {
					if (!Free(s, spot) || !RackTakes(spot.rack, _stocks[s].item, spot.crossbows) || !Allowed(spot, s) ||
						std::ranges::find(spot.refuses, _stocks[s].item.form) != spot.refuses.end() || (a_defer && Outclaimed(a_spot, s))) {
						continue;
					}
					if (!best || Better(spot, s, *best)) {
						best = s;
					}
				}
				if (best) {
					Take(a_spot, *best);
				}
			}

			// Why a bookshelf passes over a book it may show at all (BookshelfRefusal said nothing), "" when it takes it.
			std::string_view ShelfSkips(const DisplaySpot& a_spot, std::size_t a_stock) const
			{
				const auto& stock = _stocks[a_stock];
				const auto& item = stock.item;
				if (OnShelf(a_spot, item.form)) {
					return "a copy is on this shelf";
				}
				if (_waiting.contains(item.form)) {
					return "kept for the plaque or case made for it";
				}
				if (OnlyApplies(a_spot) && !Preferred(a_spot, item)) {
					return "the shelf takes only its own books";
				}
				if (!OnlyApplies(a_spot) && _onlyFor.contains(item.form)) {
					return "kept for the display made for it";
				}
				if (!Allowed(a_spot, a_stock)) {
					return "not in the shelf's categories";
				}
				const bool isNoteOrJournal = item.bookIsNote ||
				                             std::ranges::any_of(stock.categories, [](const std::string& id) { return CategoryPatternMatches("books.notes.*", id); });
				if (!Preferred(a_spot, item) && a_spot.categories.empty() && isNoteOrJournal) {
					return "a note or letter (a shelf without categories leaves notes and journals out)";
				}
				// A bookshelf submits to a storage container that claims the book more specifically (e.g., a custom filter,
				// Notes & Journals, Skill Book Storage, or an explicit/learned route), while an uncategorized shelf still
				// displays general books over broad catch-alls (books.*, books.other, *).
				if (!Preferred(a_spot, item) && stock.containerClaim) {
					std::optional<Claim> shelfClaim = ClaimOn(a_spot, a_stock);
					if (a_spot.categories.empty()) {
						const auto primary = std::ranges::find_if(stock.categories, [](const std::string& id) { return !IsUserCategoryId(id); });
						const bool plainBook = primary != stock.categories.end() && IEquals(*primary, "books.other");
						shelfClaim = plainBook ? Claim{ Claim::Tier::Category, 0, 2, true, 0 } : Claim{ Claim::Tier::Category, 0, 1, false, 0 };
					}
					if (shelfClaim && *stock.containerClaim > *shelfClaim) {
						return "claimed more specifically by a storage container";
					}
				}
				return {};
			}

			// A bookshelf's candidates, best first (`a_preferredOnly`: only its own `items`; `a_fresh`: only titles not
			// shown anywhere in the home yet, so the shelves show as many titles as they can before any repeats one).
			// Without categories, no notes or letters unless it prefers them.
			std::vector<std::size_t> ShelfCandidates(const DisplaySpot& a_spot, bool a_preferredOnly, bool a_fresh, bool a_defer) const
			{
				std::vector<std::size_t> out;
				const auto               index = static_cast<std::size_t>(&a_spot - _spots.data());
				for (std::size_t s = 0; s < _stocks.size(); ++s) {
					const auto& item = _stocks[s].item;
					if (!Free(s, a_spot) || !BookshelfTakes(item) || !ShelfSkips(a_spot, s).empty() || (a_defer && Outclaimed(index, s))) {
						continue;
					}
					if (a_preferredOnly ? !Preferred(a_spot, item) : a_fresh && _used.contains(item.form)) {
						continue;
					}
					out.push_back(s);
				}
				std::ranges::stable_sort(out, [&](std::size_t a_lhs, std::size_t a_rhs) { return Better(a_spot, a_lhs, a_rhs); });
				return out;
			}

			// Bookshelves, up to their room: every shelf takes its own preferred books first (so a shelf filled
			// earlier never takes another's), then titles the home does not show yet, then copies of titles shown
			// elsewhere (the shelf's script takes any book; one copy of a title per shelf). In the first pass of new
			// titles a shelf leaves a book to a shelf that claims it more specifically (Outclaimed: a Skill books shelf
			// over a shelf for any book) and has room; the next passes fill what room is left.
			void FillBookshelves()
			{
				for (std::size_t i = 0; i < _spots.size(); ++i) {
					if (_spots[i].kind == DisplayKind::Bookshelf && !_spots[i].full && !_spots[i].reserveOnly && _spots[i].room > 0) {
						_shelves.emplace_back(i, _spots[i].room);
					}
				}
				struct ShelfPass
				{
					bool preferredOnly, fresh, defer;
				};
				for (const auto pass : { ShelfPass{ true, false, false }, ShelfPass{ false, true, true }, ShelfPass{ false, true, false },
						 ShelfPass{ false, false, false } }) {
					for (auto& [i, left] : _shelves) {
						const auto& spot = _spots[i];
						for (const auto s : ShelfCandidates(spot, pass.preferredOnly, pass.fresh, pass.defer)) {
							if (left <= 0) {
								break;
							}
							if (Free(s, spot)) {  // another copy of the same book may have gone up just now
								Take(i, s);
								--left;
							}
						}
					}
				}
			}

		public:
			// The books no shelf took, and why (once per stock; nothing when no shelf was filled).
			std::vector<ShelfMiss> Misses() const
			{
				std::vector<ShelfMiss> out;
				if (_shelves.empty()) {
					return out;
				}
				for (std::size_t s = 0; s < _stocks.size(); ++s) {
					const auto& item = _stocks[s].item;
					if (item.type != ItemType::Book || (_start[s] > 0 && _left[s] < _start[s])) {
						continue;  // not a book, or it went up somewhere
					}
					std::string why;
					if (const auto refused = BookshelfRefusal(item)) {
						why = *refused;
					} else if (_start[s] <= 0) {
						why = "none to spare (keep rules or Deposit keep it)";
					} else {
						std::vector<std::string_view> reasons;
						for (const auto& [i, left] : _shelves) {
							auto r = ShelfSkips(_spots[i], s);
							if (r.empty()) {
								r = left <= 0 ? "no room left" : "outranked by better books";
							}
							if (std::ranges::find(reasons, r) == reasons.end()) {
								reasons.push_back(r);
							}
						}
						for (const auto r : reasons) {
							why += (why.empty() ? "" : "; ") + std::string(r);
						}
					}
					out.push_back(ShelfMiss{ s, std::move(why) });
				}
				return out;
			}

		private:
			std::span<const DisplaySpot>   _spots;
			std::span<const DisplayStock>  _stocks;
			std::vector<std::int32_t>      _left;
			std::set<FormRef>              _used;
			std::set<FormRef>              _reserved;
			std::set<FormRef>              _waiting;  // what an item plaque or case still waits for: no bookshelf takes it
			std::set<std::pair<std::size_t, FormRef>> _shelved;  // spot, title: gone up on that shelf in this plan
			std::vector<std::pair<std::size_t, std::int32_t>> _shelves;  // bookshelves filled: spot, room left
			std::vector<std::int32_t>      _start;  // _left before planning
			std::set<FormRef>              _onlyFor;  // the items of racks, mannequins and bookshelves with "only"
			std::set<std::size_t>          _filled;   // displays that took something in this plan
			std::vector<DisplayAssignment> _out;
		};
	}

	std::string_view DisplayKindName(DisplayKind a_kind) noexcept
	{
		switch (a_kind) {
		case DisplayKind::Rack:
			return "rack";
		case DisplayKind::Mannequin:
			return "mannequin";
		case DisplayKind::Item:
			return "item";
		case DisplayKind::Case:
			return "case";
		case DisplayKind::Bookshelf:
			return "bookshelf";
		default:
			return "?";
		}
	}

	std::optional<DisplayKind> ParseDisplayKind(std::string_view a_text)
	{
		for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
			if (IEquals(a_text, DisplayKindName(kind))) {
				return kind;
			}
		}
		return std::nullopt;
	}

	std::string_view DisplayFillName(DisplayFill a_fill) noexcept
	{
		switch (DisplayFillBits(static_cast<int>(a_fill))) {
		case DisplayFill::Off:
			return "Off";
		case DisplayFill::All:
			return "All";
		default:
			return {};
		}
	}

	std::optional<DisplayFill> ParseDisplayFill(std::string_view a_text)
	{
		for (const auto fill : { DisplayFill::Off, DisplayFill::All }) {
			if (IEquals(a_text, DisplayFillName(fill))) {
				return fill;
			}
		}
		if (IEquals(a_text, kUniqueSwitchName)) {
			return DisplayFill::Uniques;
		}
		if (const auto kind = ParseDisplayKind(a_text)) {
			return DisplayFillOf(*kind);
		}
		return std::nullopt;
	}

	std::vector<std::string_view> DisplayFillSwitchNames(DisplayFill a_fill)
	{
		std::vector<std::string_view> out;
		for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
			if (DisplayFillHasKind(a_fill, kind)) {
				out.push_back(DisplayKindName(kind));
			}
		}
		if (DisplayFillHas(a_fill, DisplayFill::Uniques)) {
			out.push_back(kUniqueSwitchName);
		}
		return out;
	}

	bool DisplayFillHasKind(DisplayFill a_fill, DisplayKind a_kind) noexcept
	{
		return DisplayFillHas(a_fill, DisplayFillOf(a_kind));
	}

	bool DisplayFillTakes(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique) noexcept
	{
		return DisplayFillHas(a_fill, FillSwitchOf(a_fillKind, a_unique));
	}

	bool DisplayInUse(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, bool a_listed, bool a_ignored) noexcept
	{
		if (a_listed) {
			return !a_ignored;
		}
		return DisplayFillTakes(a_fill, a_fillKind, a_unique);
	}

	bool DisplayAutoUsed(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, bool a_listed) noexcept
	{
		return !a_listed && DisplayFillTakes(a_fill, a_fillKind, a_unique);
	}

	DisplayRole DisplayRoleOf(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, const DisplayUse& a_use, bool a_asked, DisplayFill a_manual) noexcept
	{
		if (a_use.listed && a_use.ignored) {
			return DisplayRole::Leave;
		}
		if (a_use.listed && a_use.learned) {
			return a_use.putBack || a_asked || !DisplayFillTakes(a_manual, a_fillKind, a_unique) ? DisplayRole::Fill : DisplayRole::Reserve;
		}
		if (!DisplayInUse(a_fill, a_fillKind, a_unique, a_use.listed, a_use.ignored)) {
			return DisplayRole::Leave;
		}
		if (!DisplayFillTakes(a_fill, a_fillKind, a_unique)) {
			return DisplayRole::Leave;
		}
		return !a_asked && DisplayFillTakes(a_manual, a_fillKind, a_unique) ? DisplayRole::Reserve : DisplayRole::Fill;
	}

	bool IsExpectedItem(const BoundForm& a_form) noexcept
	{
		if (!a_form.playable || !a_form.named) {
			return false;
		}
		switch (a_form.type) {
		case ItemType::Weapon:
		case ItemType::Armor:
		case ItemType::Ammo:
		case ItemType::Alchemy:
		case ItemType::Ingredient:
		case ItemType::Book:
		case ItemType::Scroll:
		case ItemType::SoulGem:
		case ItemType::Misc:
			return true;
		default:
			return false;  // keys and torches (a door's key, a sconce's torch), leveled lists, anything else
		}
	}

	std::vector<FormRef> ExpectedItems(std::span<const BoundForm> a_forms)
	{
		std::vector<FormRef> out;
		for (const auto& f : a_forms) {
			if (IsExpectedItem(f) && std::ranges::find(out, f.form) == out.end()) {
				out.push_back(f.form);
			}
		}
		return out;
	}

	bool IsUniqueDisplay(DisplayKind a_kind, std::size_t a_expected) noexcept
	{
		return (a_kind == DisplayKind::Item || a_kind == DisplayKind::Case) && a_expected > 0 && a_expected <= kUniqueItemsMax;
	}

	bool IsUniqueDisplay(DisplayKind a_kind, std::span<const BoundForm> a_forms)
	{
		return IsUniqueDisplay(a_kind, ExpectedItems(a_forms).size());
	}

	std::string_view RackPivot(const ItemInfo& a_item)
	{
		if (IsShield(a_item)) {
			return "ShieldPivot01";
		}
		if (a_item.type != ItemType::Weapon) {
			return {};
		}
		// WeaponRackActivateSCRIPT.PlaceItem goes by keyword, in this order.
		static constexpr std::array<std::pair<std::string_view, std::string_view>, 9> kByKeyword{ {
			{ "WeapTypeSword", "SwordPivot01" },
			{ "WeapTypeWarAxe", "WarAxePivot01" },
			{ "WeapTypeMace", "MacePivot01" },
			{ "WeapTypeGreatsword", "GreatSwordPivot01" },
			{ "WeapTypeBattleaxe", "BattleAxePivot01" },
			{ "WeapTypeWarhammer", "WarhammerPivot01" },
			{ "WeapTypeBow", "BowPivot01" },
			{ "WeapTypeStaff", "StaffPivot01" },
			{ "WeapTypeDagger", "DaggerPivot01" },
		} };
		for (const auto& [keyword, pivot] : kByKeyword) {
			if (HasKeyword(a_item, keyword)) {
				return pivot;
			}
		}
		if (!a_item.weaponType) {
			return {};
		}
		switch (*a_item.weaponType) {
		case WeaponType::OneHandSword:
			return "SwordPivot01";
		case WeaponType::OneHandDagger:
			return "DaggerPivot01";
		case WeaponType::OneHandAxe:
			return "WarAxePivot01";
		case WeaponType::OneHandMace:
			return "MacePivot01";
		case WeaponType::TwoHandSword:
			return "GreatSwordPivot01";
		case WeaponType::TwoHandAxe:
			return "BattleAxePivot01";  // warhammers carry WeapTypeWarhammer
		case WeaponType::Bow:
		case WeaponType::Crossbow:
			return "BowPivot01";
		case WeaponType::Staff:
			return "StaffPivot01";
		default:
			return {};  // hand-to-hand: no rack node holds it
		}
	}

	bool RackTakes(RackType a_rack, const ItemInfo& a_item, bool a_crossbows)
	{
		const auto pivot = RackPivot(a_item);
		if (pivot.empty()) {
			return false;
		}
		// Crossbows carry WeapTypeBow; only the Unofficial Patch's racks have a node made for them.
		if (a_item.weaponType == WeaponType::Crossbow && !a_crossbows) {
			return false;
		}
		const bool shield = IsShield(a_item);
		const bool dagger = !shield && pivot == "DaggerPivot01";
		const bool bow = !shield && pivot == "BowPivot01";
		switch (a_rack) {
		case RackType::Any:
		case RackType::LargeCase:
			return !shield;
		case RackType::Shield:
			return shield;
		case RackType::NoDaggerOrBow:
			return !shield && !dagger && !bow;
		case RackType::Dagger:
			return dagger;
		default:
			return false;
		}
	}

	bool MannequinTakes(const ItemInfo& a_item)
	{
		return a_item.type == ItemType::Armor && !IsShield(a_item) && (a_item.armorSlots & kMannequinSlots) != 0;
	}

	std::optional<std::string_view> BookshelfRefusal(const ItemInfo& a_item)
	{
		if (a_item.type != ItemType::Book) {
			return "not a book";
		}
		if (!a_item.form.IsValid()) {
			return "unknown form";
		}
		if (!SortPlanner::CanMove(a_item)) {  // never moved at all
			return a_item.questItem ? "quest item" : a_item.name.empty() ? "nameless (a script's token)" : !a_item.playable ? "non-playable" :
			       a_item.returns   ? "comes back when stored" :
			                          "none to move";
		}
		if (a_item.customized) {
			return "a copy with data of its own (the shelf shows a plain copy and destroys it)";
		}
		if (a_item.elderScroll) {
			return "an Elder Scroll (it goes on its own display)";
		}
		return std::nullopt;
	}

	bool BookshelfTakes(const ItemInfo& a_item)
	{
		return !BookshelfRefusal(a_item).has_value();
	}

	std::int32_t BookshelfRoom(const BookshelfState& a_state)
	{
		const auto cap = a_state.markers >= 0 ? std::min(a_state.capacity, a_state.markers) : a_state.capacity;
		if (cap <= 0) {
			return 0;
		}
		std::int32_t empty = 0;
		for (std::int32_t i = 0; i < cap; ++i) {
			if (static_cast<std::size_t>(i) >= a_state.slots.size() || !a_state.slots[static_cast<std::size_t>(i)]) {
				++empty;
			}
		}
		return std::max(0, std::min({ a_state.capacity - a_state.counted, empty, cap - a_state.inside }));
	}

	bool IsDisplayCaseName(std::string_view a_modelOrEditorId)
	{
		const auto slash = a_modelOrEditorId.find_last_of("\\/");
		const auto file = slash == std::string_view::npos ? a_modelOrEditorId : a_modelOrEditorId.substr(slash + 1);
		return ToLower(file).find("displaycase") != std::string::npos;
	}

	bool InCaseBounds(const float (&a_offset)[3], float a_angleZ, const CaseBounds& a_bounds, float a_margin) noexcept
	{
		// Into the lid's frame: the inverse of its Z turn (the game turns clockwise seen from above).
		const float c = std::cos(a_angleZ);
		const float s = std::sin(a_angleZ);
		const float local[3]{ a_offset[0] * c - a_offset[1] * s, a_offset[0] * s + a_offset[1] * c, a_offset[2] };
		for (int i = 0; i < 3; ++i) {
			if (local[i] < a_bounds.min[i] - a_margin || local[i] > a_bounds.max[i] + a_margin) {
				return false;
			}
		}
		return true;
	}

	std::vector<std::uint32_t> GroupPlaques(std::span<const PlaqueSlot> a_slots)
	{
		const auto n = a_slots.size();
		std::vector<std::uint32_t> out(n, 0);
		// Clusters: plaque racks within kPlaqueReach of one another, transitively.
		std::vector<std::size_t> cluster(n, n);
		const auto within = [&](std::size_t a, std::size_t b) {
			float d2 = 0.0f;
			for (int k = 0; k < 3; ++k) {
				const float d = a_slots[a].pos[k] - a_slots[b].pos[k];
				d2 += d * d;
			}
			return d2 <= kPlaqueReach * kPlaqueReach;
		};
		for (std::size_t i = 0; i < n; ++i) {
			if (cluster[i] != n || !IsPlaqueRack(a_slots[i].rack)) {
				continue;
			}
			cluster[i] = i;
			std::vector<std::size_t> todo{ i };
			while (!todo.empty()) {
				const auto a = todo.back();
				todo.pop_back();
				for (std::size_t b = 0; b < n; ++b) {
					if (cluster[b] == n && IsPlaqueRack(a_slots[b].rack) && within(a, b)) {
						cluster[b] = i;
						todo.push_back(b);
					}
				}
			}
		}
		for (std::size_t i = 0; i < n; ++i) {
			if (cluster[i] != i) {
				continue;
			}
			std::vector<std::size_t> members;
			for (std::size_t j = 0; j < n; ++j) {
				if (cluster[j] == i) {
					members.push_back(j);
				}
			}
			if (members.size() < 2) {
				continue;  // a lone shield or side rack: a rack of its own
			}
			std::vector<std::size_t> shields;
			for (const auto m : members) {
				if (a_slots[m].rack == RackType::Shield) {
					shields.push_back(m);
				}
			}
			if (shields.empty()) {
				const auto lowest = *std::ranges::min_element(members, {}, [&](std::size_t m) { return a_slots[m].id; });
				for (const auto m : members) {
					out[m] = a_slots[lowest].id;
				}
				continue;
			}
			// Each slot to the shield rack nearest by form ID (ties: the lower one).
			const auto distance = [&](std::size_t a, std::size_t b) {
				const auto x = a_slots[a].id;
				const auto y = a_slots[b].id;
				return x > y ? x - y : y - x;
			};
			std::map<std::size_t, std::size_t> owner;
			for (const auto m : members) {
				std::size_t best = shields.front();
				for (const auto s : shields) {
					if (distance(m, s) < distance(m, best) || (distance(m, s) == distance(m, best) && a_slots[s].id < a_slots[best].id)) {
						best = s;
					}
				}
				owner[m] = best;
			}
			std::map<std::size_t, std::size_t> size;
			for (const auto& [m, s] : owner) {
				++size[s];
			}
			for (const auto& [m, s] : owner) {
				// A shield rack left alone on a shared spot is a rack of its own.
				out[m] = size[s] >= 2 ? a_slots[s].id : 0;
			}
		}
		return out;
	}

	std::vector<std::size_t> PlaqueOrder(std::span<const PlaqueSlot> a_slots)
	{
		std::vector<std::size_t> sides;
		std::vector<std::size_t> shields;
		for (std::size_t i = 0; i < a_slots.size(); ++i) {
			(a_slots[i].rack == RackType::Shield ? shields : sides).push_back(i);
		}
		const auto byId = [&](std::size_t a, std::size_t b) { return a_slots[a].id < a_slots[b].id; };
		std::ranges::sort(sides, byId);
		std::ranges::sort(shields, byId);
		std::vector<std::size_t> out;
		const auto               first = std::min<std::size_t>(1, sides.size());
		out.insert(out.end(), sides.begin(), sides.begin() + static_cast<std::ptrdiff_t>(first));
		out.insert(out.end(), shields.begin(), shields.end());
		out.insert(out.end(), sides.begin() + static_cast<std::ptrdiff_t>(first), sides.end());
		return out;
	}

	std::string PlaqueName(std::span<const std::string> a_labels, std::span<const std::string> a_gameNames)
	{
		// A label is "<kind> (<place>)" when its kind is a slot's game name or the plaque's ("Left weapon rack (by the
		// bed)"): it says where, not what. Anything else is the player's own name for it.
		const auto generic = [&](std::string_view a_kind) {
			return IEquals(a_kind, kPlaqueName) || std::ranges::any_of(a_gameNames, [&](const std::string& g) { return IEquals(a_kind, g); });
		};
		std::vector<std::string_view> own;
		std::vector<std::string_view> places;
		for (const std::string_view l : a_labels) {
			if (l.empty() || generic(l)) {
				continue;
			}
			const auto open = l.rfind(" (");
			if (open != std::string_view::npos && l.ends_with(')') && generic(l.substr(0, open))) {
				places.push_back(l.substr(open));
			} else {
				own.push_back(l);
			}
		}
		if (!own.empty()) {
			return std::string(own.front());
		}
		if (!places.empty()) {
			return std::string(kPlaqueName) + std::string(places.front());
		}
		return std::string(kPlaqueName);
	}

	std::vector<DisplayAssignment> PlanDisplays(std::span<const DisplaySpot> a_spots, std::span<const DisplayStock> a_stocks, const std::set<FormRef>& a_shown,
		std::vector<ShelfMiss>* a_shelfMisses)
	{
		Planner planner(a_spots, a_stocks, a_shown);
		auto    out = planner.Run();
		if (a_shelfMisses) {
			*a_shelfMisses = planner.Misses();
		}
		return out;
	}

	void ReserveForDisplays(std::vector<Move>& a_moves, std::span<const DisplayStock> a_stocks, std::span<const DisplayAssignment> a_assignments)
	{
		for (const auto& a : a_assignments) {
			if (a.stock >= a_stocks.size()) {
				continue;
			}
			const auto& stock = a_stocks[a.stock];
			const auto  it = std::ranges::find_if(a_moves, [&](const Move& m) { return m.stackId == stock.item.stackId && m.from == stock.from; });
			if (it != a_moves.end()) {
				it->count -= a.count;
			}
		}
		std::erase_if(a_moves, [](const Move& m) { return m.count <= 0; });
	}
}
