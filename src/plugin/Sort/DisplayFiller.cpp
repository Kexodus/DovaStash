#include "Sort/DisplayFiller.h"
#include "Timer.h"

#include "Controller.h"
#include "Game/ArmorIndex.h"
#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemMover.h"
#include "Home/Store.h"
#include "Hooks/QuietHooks.h"
#include "Integrations/QuickLoot.h"
#include "Log.h"
#include "Settings.h"
#include "Sort/DisplayWatch.h"

namespace dova::display
{
	namespace
	{
		constexpr auto kTick = std::chrono::milliseconds(100);
		constexpr int  kRackTicks = 50;     // wait up to 5 s for a dropped weapon to get its 3D
		constexpr int  kConfirmTicks = 20;  // wait up to 2 s for a rack's trigger to notice the weapon
		constexpr int  kMoveTicks = 20;     // wait up to 2 s for the VM to run MoveToNode
		constexpr int  kPlaqueTicks = 30;   // wait up to 3 s for a plaque's script
		constexpr int  kShelfTicks = 30;    // wait up to 3 s for a bookshelf's script to take its books
		constexpr int  kRefreshTicks = 50;  // wait up to 5 s for it to place them on its markers
		constexpr int  kSettleTicks = 25;   // then 2.5 s more before the shelf is counted again (a copy that falls off its marker)

		std::atomic<bool>    g_busy{ false };
		std::atomic<unsigned> g_generation{ 0 };  // bumped by Reset: a Job from another save stops touching the game
		std::set<RE::FormID> g_failed;  // racks, plaques and bookshelves that did not take their item (this session)
		// (rack, base form) pairs the rack's script turned away once its 3D showed it (a staff too long for
		// a display case); the rack is not offered that form again this session.
		std::set<std::pair<RE::FormID, RE::FormID>> g_refused;

		void Later(std::function<void()> a_fn)
		{
			timer::After(kTick, std::move(a_fn));
		}

		RE::TESObjectREFR* Ref(RE::FormID a_id)
		{
			return a_id == game::kPlayerRefID ? game::Player() : RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id);
		}

		std::string Holder(RE::FormID a_id)
		{
			return a_id == game::kPlayerRefID ? "<player>" : game::Describe(Ref(a_id));
		}

		// A copy the plaque's script could take instead of the plain one it was given: the script removes
		// "one of this item", and the copy it takes is destroyed (the plaque recreates a plain one later).
		bool HasSpecialCopy(RE::TESObjectREFR* a_holder, RE::TESBoundObject* a_object)
		{
			for (auto* x : game::ExtraStacks(a_holder, a_object)) {
				if (game::IsProtectedExtraList(x) || x->HasType<RE::ExtraHealth>() || x->HasType<RE::ExtraTextDisplayData>() ||
					x->HasType<RE::ExtraEnchantment>() || x->HasType<RE::ExtraPoison>()) {
					return true;
				}
			}
			return false;
		}

		struct Step
		{
			game::FoundDisplay  display;
			game::StackRef      stack;
			std::string         item;   // "Iron Sword" (logs)
			std::string         pivot;  // Rack
			RE::ObjectRefHandle dropped;  // Rack: the weapon in the world
			std::shared_ptr<std::atomic<bool>> moved;  // Rack: Papyrus' MoveToNode ran
			bool                done{ false };
			bool                broughtToPlayer{ false };  // Item: came from a container
			int                 reactivations{ 0 };
			std::int32_t        before{ 0 };  // Item: the player's count. Bookshelf: the shelf's count before the move
			bool                sent{ false };      // Bookshelf: moved into the shelf
			bool                accepted{ false };  // Bookshelf: its script put it on a slot
			std::int32_t        playerAfter{ 0 };   // Bookshelf: the player's count right after the moves
			bool                returned{ false };  // Bookshelf: it left the shelf after UpdateBooks and went back
		};

		// A book on a shelf before its UpdateBooks: the shelf's count, the copies of it already in the world, and the
		// containers of the shelf's cell that held it (a book the shelf's script moved into one is found there).
		struct ShelfWatch
		{
			std::int32_t                       count{ 0 };
			std::set<RE::FormID>               loose;
			std::map<RE::FormID, std::int32_t> held;
		};

		// Every container in the shelf's cell but the shelf, with how many of `a_book` it holds (none: left out).
		std::map<RE::FormID, std::int32_t> BookHolders(RE::TESObjectREFR* a_shelf, RE::TESBoundObject* a_book)
		{
			std::map<RE::FormID, std::int32_t> out;
			auto*                              cell = a_shelf ? a_shelf->GetParentCell() : nullptr;
			if (!cell || !a_book) {
				return out;
			}
			cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
				if (a_ref && a_ref != a_shelf && !a_ref->IsDeleted() && game::IsContainerRef(a_ref)) {
					if (const auto n = game::LiveCount(a_ref, a_book); n > 0) {
						out.emplace(a_ref->GetFormID(), n);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return out;
		}

		class Job : public std::enable_shared_from_this<Job>
		{
		public:
			Job(RE::FormID a_cellId, std::vector<Step> a_steps, std::map<RE::FormID, game::FoundDisplay> a_sourceShelves) :
				_cellId(a_cellId),
				_generation(g_generation.load()),
				_sourceShelves(std::move(a_sourceShelves))
			{
				for (auto& s : a_steps) {
					switch (s.display.kind) {
					case core::DisplayKind::Rack:
						_racks.push_back(std::move(s));
						break;
					case core::DisplayKind::Item:
						_plaques.push_back(std::move(s));
						break;
					case core::DisplayKind::Bookshelf:
						_shelves.push_back(std::move(s));
						break;
					default:
						_direct.push_back(std::move(s));
						break;
					}
				}
				// One shelf at a time: its books next to each other, in plan order.
				std::ranges::stable_sort(_shelves, {}, [](const Step& a_step) { return a_step.display.ref; });
			}

			void Start()
			{
				{
					game::ItemMover::SuppressScope suppress;
					for (auto& s : _direct) {
						MoveInto(s);
					}
				}
				NextRack(0);
			}

		private:
			bool StillHere() const
			{
				if (_generation != g_generation.load()) {
					return false;  // another save was loaded meanwhile: its refs, handles and stacks are gone
				}
				auto* player = game::Player();
				auto* cell = player ? player->GetParentCell() : nullptr;
				return cell && cell->GetFormID() == _cellId;
			}

			bool Movable(const Step& a_step, RE::TESObjectREFR* a_source) const
			{
				if (!a_source || a_source->IsDeleted() || a_source->IsDisabled()) {
					return false;
				}
				const auto live = game::FindLiveStack(a_source, a_step.stack.object, a_step.stack.extra);
				if (!live.found || live.count < 1 || live.isProtected) {
					logger::info("Display skipped: {} is no longer in {} (or is worn, favorited or a quest item)", a_step.item, Holder(a_step.stack.owner));
					return false;
				}
				if (!a_step.stack.extra && !game::SpecialStacks(a_source, a_step.stack.object).empty()) {
					logger::info("Display skipped: {} left in {} because a tempered, enchanted, renamed or worn copy shares it",
						a_step.item, Holder(a_step.stack.owner));
					return false;
				}
				return true;
			}

			void Placed(const Step& a_step)
			{
				++_placed;
				_touchedSources.insert(a_step.stack.owner);
				g_failed.erase(a_step.display.ref);
				// With its cell: a multi-cell home fills displays in several (the in-game suite checks per cell).
				auto*       display = Ref(a_step.display.ref);
				auto*       cell = display ? display->GetParentCell() : nullptr;
				const char* cellName = cell ? cell->GetFullName() : nullptr;
				logger::debug("Display: {} from {} on {} ({}) in {}", a_step.item, Holder(a_step.stack.owner), game::Describe(display),
					core::DisplayKindName(a_step.display.kind), cellName && *cellName ? cellName : "?");
			}

			// Mannequins and cases: a plain transfer into the display's inventory; its script does the rest.
			void MoveInto(Step& a_step)
			{
				a_step.done = true;
				auto* source = Ref(a_step.stack.owner);
				auto* target = Ref(a_step.display.ref);
				if (!source || !target || target->IsDeleted() || target->IsDisabled() || !Movable(a_step, source)) {
					++_skipped;
					return;
				}
				auto       moveLock = game::ItemMover::AcquireMoveLock();
				const auto before = game::LiveCount(target, a_step.stack.object);
				game::ClearSpuriousOwner(a_step.stack.extra, a_step.item);
				hooks::quiet::Expect(target, a_step.stack.object);         // the mannequin's script equips it: no equip sound
				hooks::quiet::Expect(game::Player(), a_step.stack.object);  // a case's script may hand it back
				source->RemoveItem(a_step.stack.object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, a_step.stack.extra, target);
				if (game::LiveCount(target, a_step.stack.object) != before + 1) {
					++_errors;
					logger::error("Display: moving {} from {} to {} did not arrive as expected (see the inventory journal)", a_step.item,
						Holder(a_step.stack.owner), game::Describe(target));
					return;
				}
				if (_sourceShelves.contains(a_step.stack.owner)) {
					_touchedShelves.insert(a_step.stack.owner);
				}
				Placed(a_step);
			}

			// Racks, one at a time, the way WeaponRackActivateSCRIPT places the equipped weapon: drop the very
			// copy, wait for its 3D, make it keyframed and move it onto the trigger's pivot node. Then the
			// script's bookkeeping (game::DisableRack, game::RecordRackItem): the activator is disabled (that is
			// how the game knows the rack holds something, and lets the player take the weapon down). If the
			// activator stays enabled, the weapon is taken back. Unlike the script's drop (in front of the
			// player), the copy is dropped on the rack's node and put there exactly in the same task, before a
			// frame is drawn, so it never exists anywhere near the player; from then until the bookkeeping it is
			// hidden, held (keyframed as soon as it has 3D) and can't be taken (game::HideDropped); every way out
			// shows it again (game::ShowDropped).
			void NextRack(std::size_t a_index)
			{
				if (!StillHere()) {
					return Abort();
				}
				if (a_index >= _racks.size()) {
					return NextPlaque(0);
				}
				auto& s = _racks[a_index];
				auto* player = game::Player();
				auto* source = Ref(s.stack.owner);
				auto* rack = Ref(s.display.ref);
				auto* trigger = Ref(s.display.trigger);
				auto* root = trigger ? trigger->Get3D() : nullptr;
				auto* node = root ? root->GetObjectByName(s.pivot) : nullptr;
				// A disabled activator alone does not mean the rack is taken: a mod can disable an empty rack's, and it was
				// planned as one that takes a weapon (game::DisplayFull). Something put on it since the plan does.
				const bool taken = rack && node && !rack->IsDeleted() && game::DisplayFull(s.display);
				if (!source || !rack || !node || rack->IsDeleted() || taken || !Movable(s, source)) {
					if (!node && source && rack) {
						logger::warn("Display skipped: {} has no {} node for {}", game::Describe(rack), s.pivot, s.item);
					} else if (taken) {
						logger::info("Display skipped: something is on {} by now, so {} stays in {}", game::Describe(rack), s.item, Holder(s.stack.owner));
					}
					s.done = true;
					++_skipped;
					return NextRack(a_index + 1);
				}
				auto* const origOwner = s.stack.extra ? s.stack.extra->GetOwner() : nullptr;
				{
					// Dropped on the rack's node, never in front of the player (from the player or a container alike).
					game::ItemMover::SuppressScope suppress;
					const auto                     spot = node->world.translate;
					s.dropped = source->RemoveItem(s.stack.object, 1, RE::ITEM_REMOVE_REASON::kDropping, s.stack.extra, nullptr, &spot);
				}
				auto dropped = s.dropped.get();
				if (!dropped) {
					s.done = true;
					++_errors;
					logger::error("Display: dropping {} from {} for {} gave no reference (see the inventory journal)", s.item, Holder(s.stack.owner),
						game::Describe(rack));
					return NextRack(a_index + 1);
				}
				game::RestoreDroppedOwnership(dropped.get(), origOwner, s.item);
				// Exactly on the node (where the move ends) whatever the drop did (an actor may drop at its feet),
				// still in this task: no frame shows it anywhere else. Then hidden, held and out of reach until it is
				// up (ConfirmRack shows it).
				game::MoveToNodeDirect(dropped.get(), trigger, s.pivot);
				game::HideDropped(dropped.get());
				const auto at = dropped->GetPosition();
				if (const auto off = at.GetDistance(node->world.translate); off > 5.0f) {
					logger::warn("Display: {} for {} lies {:.0f} units off its {} after the drop; it is moved there once its 3D is loaded", s.item,
						game::Describe(rack), off, s.pivot);
				}
				logger::debug("Display: {} for {} dropped on its {} ({:.0f} units from you), hidden and held until it is up", s.item, game::Describe(rack),
					s.pivot, player ? at.GetDistance(player->GetPosition()) : 0.0f);
				Later([self = shared_from_this(), a_index]() { self->WaitFor3D(a_index, 1); });
			}

			void WaitFor3D(std::size_t a_index, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				auto& s = _racks[a_index];
				auto  ref = s.dropped.get();
				auto* trigger = Ref(s.display.trigger);
				if (!ref || !trigger) {
					s.done = true;
					++_errors;
					game::ShowDropped();
					logger::error("Display: {} for {} disappeared before it was placed", s.item, game::Describe(Ref(s.display.ref)));
					return NextRack(a_index + 1);
				}
				if (!ref->Is3DLoaded()) {
					if (a_tick < kRackTicks) {
						Later([self = shared_from_this(), a_index, a_tick]() { self->WaitFor3D(a_index, a_tick + 1); });
						return;
					}
					logger::warn("Display: {} had no 3D after {} s, so it can't be fixed on {}", s.item, kRackTicks / 10, game::Describe(Ref(s.display.ref)));
					TakeBack(s);
					return NextRack(a_index + 1);
				}
				game::HideDropped(ref.get());  // in case its 3D came without the load event
				// The node the rack's script would pick, now that the weapon's own nodes are known (the
				// Unofficial Patch's script also turns some staves away here).
				const auto placement = game::RackNode(s.display, ref.get(), s.pivot);
				if (placement.node.empty()) {
					if (auto* base = ref->GetBaseObject()) {
						g_refused.emplace(s.display.ref, base->GetFormID());
					}
					logger::info("Display: {} does not take {}: {} (as its script would refuse it); it is not offered again this session",
						game::Describe(Ref(s.display.ref)), s.item, placement.refusal);
					TakeBack(s);
					return NextRack(a_index + 1);
				}
				if (placement.node != s.pivot) {
					logger::debug("Display: {} goes on {} of {} (the Unofficial Patch's choice)", s.item, placement.node, game::Describe(Ref(s.display.ref)));
					s.pivot = placement.node;
				}
				ref->SetMotionType(RE::hkpMotion::MotionType::kKeyframed, true);
				s.moved = game::PapyrusMoveToNode(ref.get(), trigger, s.pivot);
				if (!s.moved) {
					logger::debug("Display: Papyrus' MoveToNode could not be called for {}; moving it directly", s.item);
					if (!game::MoveToNodeDirect(ref.get(), trigger, s.pivot)) {
						logger::warn("Display: {} has no {} (or no 3D) any more for {}", game::Describe(Ref(s.display.ref)), s.pivot, s.item);
						TakeBack(s);
						return NextRack(a_index + 1);
					}
					Later([self = shared_from_this(), a_index]() { self->ConfirmRack(a_index, 1); });
					return;
				}
				Later([self = shared_from_this(), a_index]() { self->WaitMoved(a_index, 1); });
			}

			// The move runs on the VM's next update; the bookkeeping waits for it (a tick after it, like the
			// script's own short wait). If the VM does not get to it, the weapon is moved directly.
			void WaitMoved(std::size_t a_index, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				auto& s = _racks[a_index];
				if (!*s.moved) {
					if (a_tick < kMoveTicks) {
						Later([self = shared_from_this(), a_index, a_tick]() { self->WaitMoved(a_index, a_tick + 1); });
						return;
					}
					auto  ref = s.dropped.get();
					auto* trigger = Ref(s.display.trigger);
					logger::warn("Display: the VM did not move {} onto {} within {} s; moving it directly", s.item, game::Describe(Ref(s.display.ref)),
						kMoveTicks / 10);
					if (!ref || !trigger || !game::MoveToNodeDirect(ref.get(), trigger, s.pivot)) {
						logger::warn("Display: {} has no {} (or no 3D) any more for {}", game::Describe(Ref(s.display.ref)), s.pivot, s.item);
						TakeBack(s);
						return NextRack(a_index + 1);
					}
				}
				Later([self = shared_from_this(), a_index]() { self->ConfirmRack(a_index, 1); });
			}

			// A tick after the move (like the script's own short wait, so the trigger events of the move
			// are past), the bookkeeping the rack's script does; a rack without that script must have its
			// trigger disable the activator.
			void ConfirmRack(std::size_t a_index, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				auto& s = _racks[a_index];
				auto* rack = Ref(s.display.ref);
				if (a_tick == 1) {
					game::DisableRack(s.display);
				}
				if (rack && rack->IsDisabled()) {
					if (auto ref = s.dropped.get()) {
						game::RecordRackItem(s.display, ref.get());
					}
					game::ShowDropped();  // up and recorded: it appears on the rack (never seen on the way)
					s.done = true;
					Placed(s);
					return NextRack(a_index + 1);
				}
				if (a_tick < kConfirmTicks) {
					Later([self = shared_from_this(), a_index, a_tick]() { self->ConfirmRack(a_index, a_tick + 1); });
					return;
				}
				g_failed.insert(s.display.ref);
				logger::warn("Display: {} did not take {} within {} s (its activator is still enabled), so the game would not let you take it down; "
							 "Deposit and Sort all leave it alone for the rest of this session",
					game::Describe(rack), s.item, kConfirmTicks / 10);
				TakeBack(s);
				NextRack(a_index + 1);
			}

			// A weapon that could not go up properly goes into the player's inventory (with its extra data),
			// shown again first (it stays visible wherever it is if it can't be picked up).
			void TakeBack(Step& a_step)
			{
				a_step.done = true;
				++_errors;
				game::ShowDropped();
				auto ref = a_step.dropped.get();
				auto* player = game::Player();
				if (!ref || !player) {
					return;
				}
				auto*      base = ref->GetBaseObject();
				const auto before = base ? game::LiveCount(player, base) : 0;
				player->PickUpObject(ref.get(), 1, false, false);
				if (base && game::LiveCount(player, base) != before + 1) {
					const auto at = ref->GetPosition();
					logger::error("Display: {} could not be put in your inventory; it lies at {:.0f}, {:.0f}, {:.0f} by {}", a_step.item, at.x, at.y, at.z,
						game::Describe(Ref(a_step.display.ref)));
					return;
				}
				++_takenBack;
				logger::info("Display: {} is in your inventory now", a_step.item);
			}

			// Plaques: one at a time, activated for the player with the item in the inventory.
			void NextPlaque(std::size_t a_index)
			{
				if (!StillHere()) {
					return Abort();
				}
				if (a_index >= _plaques.size()) {
					return NextShelf(0);
				}
				auto& s = _plaques[a_index];
				auto* player = game::Player();
				auto* plaque = Ref(s.display.ref);
				auto* source = Ref(s.stack.owner);
				if (!plaque || plaque->IsDeleted() || plaque->IsDisabled() || !source || !Movable(s, source)) {
					++_skipped;
					return NextPlaque(a_index + 1);
				}
				if (HasSpecialCopy(player, s.stack.object)) {
					logger::info("Display skipped: you carry a tempered, renamed, enchanted, worn or favorited {}; {} could take that copy, so place it yourself",
						s.item, game::Describe(plaque));
					++_skipped;
					return NextPlaque(a_index + 1);
				}
				// A plaque made for several items (a form list: claws, gems) shows the first of them the player
				// carries, which may not be the one brought for it.
				for (auto* other : s.display.items) {
					if (other != s.stack.object && game::LiveCount(player, other) > 0) {
						logger::info("Display skipped: you carry {} too, which {} could take instead of {}; place it yourself", game::Describe(other),
							game::Describe(plaque), s.item);
						++_skipped;
						return NextPlaque(a_index + 1);
					}
				}
				if (source != player) {
					game::ItemMover::SuppressScope suppress;
					const auto                     before = game::LiveCount(player, s.stack.object);
					game::ClearSpuriousOwner(s.stack.extra, s.item);
					game::ItemMover::NoteTaken(s.stack.object->GetFormID(), source->GetFormID());
					source->RemoveItem(s.stack.object, 1, RE::ITEM_REMOVE_REASON::kRemove, s.stack.extra, player);
					if (game::LiveCount(player, s.stack.object) != before + 1) {
						++_errors;
						logger::error("Display: could not take {} from {} for {}", s.item, Holder(s.stack.owner), game::Describe(plaque));
						return NextPlaque(a_index + 1);
					}
					s.broughtToPlayer = true;
					if (_sourceShelves.contains(s.stack.owner)) {
						_touchedShelves.insert(s.stack.owner);
					}
				}
				s.before = game::LiveCount(player, s.stack.object);
				hooks::quiet::Expect(player, s.stack.object);  // its script takes it from the player: no sound, no "removed" line
				plaque->ActivateRef(player, 0, nullptr, 0, false);
				Later([self = shared_from_this(), a_index]() { self->PollPlaque(a_index, 1); });
			}

			void PollPlaque(std::size_t a_index, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				auto&      s = _plaques[a_index];
				auto*      player = game::Player();
				auto*      plaque = Ref(s.display.ref);
				const auto now = game::LiveCount(player, s.stack.object);
				if (now < s.before) {
					Placed(s);
					return NextPlaque(a_index + 1);
				}
				if (now > s.before && plaque && s.reactivations == 0) {
					// It was full and handed its item back: activate again to put it back up.
					logger::debug("Display: {} gave back {} (it was full); activating it again", game::Describe(plaque), s.item);
					++s.reactivations;
					s.before = now;
					hooks::quiet::Expect(player, s.stack.object);
					plaque->ActivateRef(player, 0, nullptr, 0, false);
					Later([self = shared_from_this(), a_index]() { self->PollPlaque(a_index, 1); });
					return;
				}
				if (a_tick < kPlaqueTicks) {
					Later([self = shared_from_this(), a_index, a_tick]() { self->PollPlaque(a_index, a_tick + 1); });
					return;
				}
				++_errors;
				g_failed.insert(s.display.ref);
				logger::warn("Display: {} did not take {} within {} s; Deposit and Sort all leave it alone for the rest of this session",
					game::Describe(plaque), s.item, kPlaqueTicks / 10);
				if (s.broughtToPlayer) {
					if (auto* container = Ref(s.stack.owner); container && !container->IsDeleted() && !container->IsDisabled()) {
						const auto livePlain = game::FindLiveStack(player, s.stack.object, nullptr);
						if (!HasSpecialCopy(player, s.stack.object) && livePlain.found && !livePlain.isProtected && livePlain.count >= 1) {
							auto                           moveLock = game::ItemMover::AcquireMoveLock();
							game::ItemMover::SuppressScope suppress;
							game::ItemMover::NoteStored(s.stack.object->GetFormID(), container->GetFormID());
							player->RemoveItem(s.stack.object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, container);
							logger::info("Display: {} went back to {}", s.item, game::Describe(container));
						} else {
							logger::info("Display: {} stays in your inventory (a special or protected copy is carried)", s.item);
						}
					}
				}
				NextPlaque(a_index + 1);
			}

			// Bookshelves, one at a time: the books go into the shelf the way the player puts them in, so its
			// script's OnItemAdded writes each one into a slot (never more than the room it leaves, read again
			// now). Once it took them, its own UpdateBooks shows them on its markers (game::RefreshBookshelf).
			// A book it hands back (to the player) goes back where it came from; one it does not take within
			// 3 s stays in the shelf (open it to take it). Either way Deposit and Sort all leave that shelf
			// alone for the session.
			void NextShelf(std::size_t a_first)
			{
				if (!StillHere()) {
					return Abort();
				}
				if (a_first >= _shelves.size()) {
					return Finish();
				}
				auto last = a_first;
				while (last < _shelves.size() && _shelves[last].display.ref == _shelves[a_first].display.ref) {
					++last;
				}
				const auto&  display = _shelves[a_first].display;
				auto*        shelf = Ref(display.ref);
				auto*        player = game::Player();
				const auto   room = shelf ? core::BookshelfRoom(game::BookshelfStateOf(display)) : 0;
				std::int32_t sent = 0;
				for (auto i = a_first; i < last; ++i) {
					auto& s = _shelves[i];
					s.done = true;
					auto* source = Ref(s.stack.owner);
					if (shelf && sent >= room) {
						logger::info("Display skipped: {} has no room for {} any more", game::Describe(shelf), s.item);
						++_skipped;
						continue;
					}
					if (!shelf || shelf->IsDeleted() || shelf->IsDisabled() || !source || !Movable(s, source)) {
						++_skipped;
						continue;
					}
					auto                           moveLock = game::ItemMover::AcquireMoveLock();
					game::ItemMover::SuppressScope suppress;
					s.before = game::LiveCount(shelf, s.stack.object);
					game::ClearSpuriousOwner(s.stack.extra, s.item);
					hooks::quiet::Expect(player, s.stack.object);  // a book its script hands back
					source->RemoveItem(s.stack.object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, s.stack.extra, shelf);
					if (game::LiveCount(shelf, s.stack.object) != s.before + 1) {
						++_errors;
						logger::error("Display: moving {} from {} to {} did not arrive as expected (see the inventory journal)", s.item, Holder(s.stack.owner),
							game::Describe(shelf));
						continue;
					}
					s.sent = true;
					++sent;
				}
				if (sent == 0) {
					return NextShelf(last);
				}
				for (auto i = a_first; i < last; ++i) {
					_shelves[i].playerAfter = game::LiveCount(player, _shelves[i].stack.object);
				}
				Later([self = shared_from_this(), a_first, last]() { self->PollShelf(a_first, last, 1); });
			}

			void PollShelf(std::size_t a_first, std::size_t a_last, int a_tick)
			{
				if (!StillHere()) {
					return Abort();  // what went in stays in the shelf
				}
				const auto& display = _shelves[a_first].display;
				auto*       shelf = Ref(display.ref);
				const auto  slots = game::BookshelfSlots(display);
				bool        waiting = false;
				for (auto i = a_first; i < a_last; ++i) {
					auto& s = _shelves[i];
					if (!s.sent || s.accepted) {
						continue;
					}
					if (!shelf || game::LiveCount(shelf, s.stack.object) < s.before + 1) {
						s.sent = false;
						HandedBack(s);
					} else if (std::ranges::find(slots, s.stack.object->GetFormID()) != slots.end()) {
						s.accepted = true;
						Placed(s);
					} else {
						waiting = true;
					}
				}
				if (waiting && a_tick < kShelfTicks) {
					Later([self = shared_from_this(), a_first, a_last, a_tick]() { self->PollShelf(a_first, a_last, a_tick + 1); });
					return;
				}
				bool any = false;
				for (auto i = a_first; i < a_last; ++i) {
					auto& s = _shelves[i];
					any = any || s.accepted;
					if (s.sent && !s.accepted) {
						++_errors;
						g_failed.insert(display.ref);
						logger::warn("Display: {} did not take {} within {} s; it stays in the shelf (open it to take it), and Deposit and Sort all leave "
									 "the shelf alone for the rest of this session",
							game::Describe(shelf), s.item, kShelfTicks / 10);
					}
				}
				if (!any) {
					return NextShelf(a_last);
				}
				_watch.clear();
				for (auto i = a_first; i < a_last; ++i) {
					auto* object = _shelves[i].stack.object;
					if (_shelves[i].accepted && shelf && !_watch.contains(object)) {
						_watch[object] = ShelfWatch{ game::LiveCount(shelf, object), game::LooseBooks(display, object), BookHolders(shelf, object) };
					}
				}
				_refresh = game::RefreshBookshelf(display);
				Later([self = shared_from_this(), a_first, a_last]() { self->WaitShelf(a_first, a_last, 1); });
			}

			// The shelf's script gave a book back (to the player): it goes back where it came from.
			void HandedBack(Step& a_step)
			{
				++_errors;
				g_failed.insert(a_step.display.ref);
				auto*      player = game::Player();
				auto*      source = Ref(a_step.stack.owner);
				const auto shelf = game::Describe(Ref(a_step.display.ref));
				logger::warn("Display: {} gave {} back (its script found no room); Deposit and Sort all leave it alone for the rest of this session", shelf,
					a_step.item);
				if (!player || !source || source == player) {
					logger::info("Display: {} is in your inventory", a_step.item);
					return;
				}
				if (game::LiveCount(player, a_step.stack.object) > a_step.playerAfter) {
					const auto livePlain = game::FindLiveStack(player, a_step.stack.object, nullptr);
					if (!HasSpecialCopy(player, a_step.stack.object) && livePlain.found && !livePlain.isProtected && livePlain.count >= 1 &&
						!source->IsDeleted() && !source->IsDisabled()) {
						auto                           moveLock = game::ItemMover::AcquireMoveLock();
						game::ItemMover::SuppressScope suppress;
						game::ItemMover::NoteStored(a_step.stack.object->GetFormID(), source->GetFormID());
						player->RemoveItem(a_step.stack.object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, source);
						logger::info("Display: {} went back to {}", a_step.item, game::Describe(source));
					} else {
						logger::info("Display: {} stays in your inventory (a special or protected copy is carried)", a_step.item);
					}
				} else {
					logger::warn("Display: {} is not in your inventory either; look in {}", a_step.item, shelf);
				}
			}

			// The books show once the shelf's UpdateBooks ran; it finishes on its own if it takes longer. Then the
			// shelf is counted again (SettleShelf).
			void WaitShelf(std::size_t a_first, std::size_t a_next, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				if (_refresh && *_refresh == 0 && a_tick < kRefreshTicks) {
					Later([self = shared_from_this(), a_first, a_next, a_tick]() { self->WaitShelf(a_first, a_next, a_tick + 1); });
					return;
				}
				if (_refresh && *_refresh == 0) {
					logger::debug("Display: a bookshelf is still placing its books after {} s; it finishes on its own", kRefreshTicks / 10);
				}
				const bool placed = !_refresh || *_refresh != -1;  // -1: UpdateBooks did not run, nothing was replaced
				_refresh.reset();
				if (!placed) {
					_watch.clear();
					return NextShelf(a_next);
				}
				SettleShelf(a_first, a_next, 1);
			}

			// A copy UpdateBooks put on a marker that leaves the shelf's trigger (it falls off: the marker is
			// outside the trigger or has nothing under it) makes the trigger take the book out of the shelf's
			// container, as if the player had picked it up. A moment later the shelf is counted again; a book
			// that left it goes back where it came from (its loose copy is removed), and Deposit and Sort all
			// leave the shelf alone for the rest of the session.
			void SettleShelf(std::size_t a_first, std::size_t a_next, int a_tick)
			{
				if (!StillHere()) {
					return Abort();
				}
				if (a_tick < kSettleTicks) {
					Later([self = shared_from_this(), a_first, a_next, a_tick]() { self->SettleShelf(a_first, a_next, a_tick + 1); });
					return;
				}
				const auto& display = _shelves[a_first].display;
				auto*       shelf = Ref(display.ref);
				for (auto& [object, watch] : _watch) {
					auto lost = shelf ? watch.count - game::LiveCount(shelf, object) : 0;
					if (lost <= 0) {
						continue;
					}
					g_failed.insert(display.ref);
					auto fresh = game::LooseBooks(display, object);
					std::erase_if(fresh, [&](RE::FormID a_id) { return watch.loose.contains(a_id); });
					for (auto i = a_next; i-- > a_first && lost > 0;) {
						auto& s = _shelves[i];
						if (s.accepted && !s.returned && s.stack.object == object) {
							s.returned = true;
							--lost;
							Returned(s, fresh, watch.held);
						}
					}
				}
				_watch.clear();
				NextShelf(a_next);
			}

			// A book that left the shelf after its UpdateBooks: its loose copy (if found) is removed and the book
			// goes back where it came from. If no copy is found and the player's count went up, the player took it.
			// Else a container of the cell that holds one more than before (`a_held`, counted before the shelf's
			// UpdateBooks; what is found is counted in) gives that copy back; only when none does is a copy made.
			void Returned(const Step& a_step, std::set<RE::FormID>& a_fresh, std::map<RE::FormID, std::int32_t>& a_held)
			{
				--_placed;
				++_skipped;
				auto*      player = game::Player();
				auto*      source = Ref(a_step.stack.owner);
				const auto shelf = game::Describe(Ref(a_step.display.ref));
				RE::TESObjectREFR* copy = nullptr;
				while (!copy && !a_fresh.empty()) {
					copy = RE::TESForm::LookupByID<RE::TESObjectREFR>(*a_fresh.begin());
					a_fresh.erase(a_fresh.begin());
				}
				if (!copy && player && game::LiveCount(player, a_step.stack.object) > a_step.playerAfter) {
					logger::info("Display: {} is no longer in {}; you have it", a_step.item, shelf);
					return;
				}
				if (!source) {
					source = player;
				}
				if (copy) {
					const auto at = copy->GetPosition();
					logger::warn("Display: {} fell off {} (its copy lies at {:.0f}, {:.0f}, {:.0f}) and its trigger took the book out; Deposit and Sort all "
								 "leave the shelf alone for the rest of this session",
						a_step.item, shelf, at.x, at.y, at.z);
					copy->Disable();
					copy->SetDelete(true);
				} else {
					logger::warn("Display: {} is no longer in {} and no loose copy of it is in the cell; Deposit and Sort all leave the shelf alone for "
								 "the rest of this session",
						a_step.item, shelf);
				}
				if (!source) {
					logger::error("Display: {} could not be put back (its container is gone)", a_step.item);
					return;
				}
				game::ItemMover::SuppressScope suppress;
				if (!copy) {
					// The shelf's script may have moved the book into a container of the cell: that copy goes back.
					auto* shelfRef = Ref(a_step.display.ref);
					for (const auto& [id, n] : BookHolders(shelfRef, a_step.stack.object)) {
						auto& had = a_held[id];
						if (n <= had) {
							continue;
						}
						++had;  // counted in: another lost copy looks for one more
						auto* holder = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
						if (!holder || holder == source) {
							logger::info("Display: {} is in {} again", a_step.item, game::Describe(holder));
							return;
						}
						const auto was = game::LiveCount(source, a_step.stack.object);
						game::ItemMover::NoteStored(a_step.stack.object->GetFormID(), source->GetFormID());
						holder->RemoveItem(a_step.stack.object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, source);
						if (game::LiveCount(source, a_step.stack.object) == was + 1) {
							logger::info("Display: {} was in {}; it went back to {}", a_step.item, game::Describe(holder),
								Holder(source == player ? game::kPlayerRefID : a_step.stack.owner));
							return;
						}
						logger::warn("Display: {} is in {} and could not be moved back; it stays there", a_step.item, game::Describe(holder));
						return;
					}
					logger::warn("Display: {} was found nowhere in the cell; leaving it alone rather than fabricating a copy", a_step.item);
					return;
				}
				const auto before = game::LiveCount(source, a_step.stack.object);
				game::ItemMover::NoteStored(a_step.stack.object->GetFormID(), source->GetFormID());
				source->AddObjectToContainer(a_step.stack.object, nullptr, 1, nullptr);
				if (game::LiveCount(source, a_step.stack.object) != before + 1) {
					logger::error("Display: {} could not be put back in {}", a_step.item, Holder(source == player ? game::kPlayerRefID : a_step.stack.owner));
					return;
				}
				logger::info("Display: {} went back to {}", a_step.item, Holder(source == player ? game::kPlayerRefID : a_step.stack.owner));
			}

			void RefreshUIAfterFill() const
			{
				if (_placed <= 0) {
					return;
				}
				for (const auto srcId : _touchedSources) {
					if (auto* ref = Ref(srcId)) {
						RE::SendUIMessage::SendInventoryUpdateMessage(ref, nullptr);
					}
				}
				integrations::quickloot::Refresh();
				Controller::Get().UI().OnHomeChanged();
			}

			void Abort()
			{
				if (_generation != g_generation.load()) {
					logger::info("Displays: a game was loaded while items were being put up; stopped ({} were up before)", _placed);
					return;  // nothing of this job exists in the loaded game (Reset cleared the busy flag)
				}
				// A weapon dropped for a rack and not up yet must not stay on the floor.
				for (auto& s : _racks) {
					if (!s.done && s.dropped.get()) {
						TakeBack(s);
					}
				}
				game::ShowDropped();  // nothing stays hidden (TakeBack already showed it)
				logger::info("Displays: the player left the home; {} items were put up, the rest stays where it is", _placed);
				g_busy = false;
				RefreshUIAfterFill();
				Controller::Get().OnDisplayFillFinished(_cellId);
			}

			void Finish()
			{
				for (const auto shelfId : _touchedShelves) {
					if (std::ranges::any_of(_shelves, [&](const Step& s) { return s.display.ref == shelfId && s.accepted; })) {
						continue;  // already refreshed after receiving new books
					}
					if (const auto it = _sourceShelves.find(shelfId); it != _sourceShelves.end()) {
						(void)game::RefreshBookshelf(it->second);
					}
				}
				game::ShowDropped();  // nothing stays hidden (every rack step already showed its weapon)
				g_busy = false;
				RefreshUIAfterFill();
				logger::info("Displays: put {} items on display ({} skipped, {} errors)", _placed, _skipped, _errors);
				if (_placed > 0 || _errors > 0) {
					auto message = std::format("Dova Stash: put {} item{} on display", _placed, _placed == 1 ? "" : "s");
					if (_takenBack > 0) {
						message += std::format(" ({} couldn't go up and {} in your inventory)", _takenBack, _takenBack == 1 ? "is" : "are");
					} else if (_errors > 0) {
						message += std::format(" ({} failed, see DovaStash.log)", _errors);
					}
					Controller::Get().Notify(ui::Notice::Fill, message, _placed > 0 ? ui::Outcome::Done : ui::Outcome::Failed);
				}
				Controller::Get().OnDisplayFillFinished(_cellId);
			}

			RE::FormID        _cellId;
			unsigned          _generation;
			std::vector<Step> _direct;
			std::vector<Step> _racks;
			std::vector<Step> _plaques;
			std::vector<Step> _shelves;
			std::map<RE::FormID, game::FoundDisplay> _sourceShelves;
			std::set<RE::FormID>                     _touchedShelves;
			std::set<RE::FormID>                     _touchedSources;
			std::shared_ptr<std::atomic<int>> _refresh;  // the bookshelf whose books are being placed (game::RefreshBookshelf)
			std::map<RE::TESBoundObject*, ShelfWatch> _watch;  // that shelf's books before its UpdateBooks (SettleShelf)
			std::int32_t      _placed{ 0 };
			std::int32_t      _skipped{ 0 };
			std::int32_t      _errors{ 0 };
			std::int32_t      _takenBack{ 0 };
		};

		std::optional<core::FormRef> RefOf(RE::FormID a_id)
		{
			return game::ToFormRef(RE::TESForm::LookupByID(a_id));
		}

		std::vector<core::FormRef> Refs(const std::vector<RE::TESBoundObject*>& a_forms)
		{
			std::vector<core::FormRef> out;
			for (auto* f : a_forms) {
				if (auto r = game::ToFormRef(f)) {
					out.push_back(std::move(*r));
				}
			}
			return out;
		}

		// The displays the layout uses: its `displays` entries that are not ignored (turned on with the hotkey,
		// or listed by a template). An entry can change the items of what the scripts revealed, or add a
		// display they don't reveal (it then needs `kind`).
		std::vector<game::FoundDisplay> UsedDisplays(const core::Layout& a_layout, const std::vector<game::FoundDisplay>& a_found)
		{
			std::vector<game::FoundDisplay> out;
			for (const auto& b : a_layout.displays) {
				if (b.ignored) {
					continue;
				}
				auto* ref = game::LookupRef(b.ref);
				if (!ref) {
					logger::debug("Displays: layout entry {} does not resolve (plugin missing?)", b.ref.ToString());
					continue;
				}
				if (std::ranges::find(out, ref->GetFormID(), &game::FoundDisplay::ref) != out.end()) {
					continue;
				}
				const auto it = std::ranges::find(a_found, ref->GetFormID(), &game::FoundDisplay::ref);
				std::optional<game::FoundDisplay> d;
				if (it != a_found.end()) {
					d = *it;
					if (b.kind && *b.kind != d->kind && log::FirstTime(std::format("display-kind:{:08X}", ref->GetFormID()))) {
						logger::warn("Displays: layout says {} is a {}, its script makes it a {}; using {}", game::Describe(ref),
							core::DisplayKindName(*b.kind), core::DisplayKindName(d->kind), core::DisplayKindName(d->kind));
					}
				} else {
					d = b.kind ? game::DeclaredDisplay(ref, *b.kind) : std::nullopt;
					if (!d) {
						// Only judged with its 3D, in the player's cell: from another area (the grounds, a cellar) its scripts
						// reveal nothing, and the once-per-session warning would then hide a genuine one later.
						auto* player = game::Player();
						if (!ref->Is3DLoaded() || !player || ref->GetParentCell() != player->GetParentCell()) {
							logger::debug("Displays: layout entry {} not judged here (not loaded in the player's cell)", b.ref.ToString());
							continue;
						}
						if (log::FirstTime(std::format("display-entry:{:08X}", ref->GetFormID()))) {
							logger::warn("Displays: layout entry {} ({}) is no display Dova Stash can fill{}", b.ref.ToString(), game::Describe(ref),
								b.kind ? "" : " (give it a \"kind\")");
						}
						continue;
					}
				}
				if (!b.items.empty()) {
					d->items.clear();
					for (const auto& f : b.items) {
						if (auto* form = game::LookupForm(f); form && form->As<RE::TESBoundObject>()) {
							d->items.push_back(form->As<RE::TESBoundObject>());
						}
					}
				}
				if (it == a_found.end()) {
					d->unique = core::IsUniqueDisplay(d->kind, d->items.size());  // declared by `kind`: its entry's items are all it says
				}
				out.push_back(std::move(*d));
			}
			return out;
		}
	}

	std::string FillKindsText(core::DisplayFill a_fill)
	{
		std::vector<std::string_view> names;
		if (core::DisplayFillHas(a_fill, core::DisplayFill::Uniques)) {
			names.push_back("uniques");
		}
		static constexpr std::array<std::pair<core::DisplayKind, std::string_view>, 5> kKinds{ { { core::DisplayKind::Rack, "racks" },
			{ core::DisplayKind::Mannequin, "mannequins" }, { core::DisplayKind::Item, "plaques" }, { core::DisplayKind::Case, "cases" },
			{ core::DisplayKind::Bookshelf, "bookshelves" } } };
		for (const auto& [kind, name] : kKinds) {
			if (core::DisplayFillHasKind(a_fill, kind)) {
				names.push_back(name);
			}
		}
		std::string out;
		for (std::size_t i = 0; i < names.size(); ++i) {
			out += i == 0 ? "" : i + 1 == names.size() ? " and " : ", ";
			out += names[i];
		}
		return out;
	}

	bool Busy() noexcept
	{
		return g_busy.load();
	}

	void Reset(std::string_view a_why)
	{
		++g_generation;
		g_failed.clear();
		g_refused.clear();
		if (g_busy.exchange(false)) {
			logger::info("Displays: {}; the items being put up are left where the loaded game has them", a_why);
		}
		game::ShowDropped();  // the hidden-weapon id belongs to the old game; nothing in the new one is culled by it
	}

	Prepared Prepare(const home::Home& a_home, RE::TESObjectCELL* a_cell, std::vector<core::DisplayStock> a_stocks, std::span<const RE::FormID> a_only, bool a_force,
		game::StackTable* a_stacks)
	{
		Prepared out;
		if (!a_home.layout || !a_cell) {
			return out;
		}
		// Which displays fill (DESIGN §8.4): the home's own switches, else the global ones; every display goes by one switch
		// (core::FillSwitchOf). Every available display of an enabled kind is used automatically, in the setup or not, unless
		// the setup turned it off (ignored). Learned displays (hand-placed, core/DisplayLearn.h) follow no switch: they
		// keep their own items reserved, and fill only to be put back (core::DisplayRoleOf).
		// Explicit mannequin actions (`a_force`) always run regardless of global/home fill mode.
		const auto& layout = *a_home.layout;
		const auto  sorting = Settings::GetSingleton().GetSorting();
		const auto  mode = a_force ? core::DisplayFill::All : layout.FillDisplays(sorting.FillMode());
		const auto  manual = layout.manualFill.value_or(sorting.ManualFill());
		const bool  waiting = std::ranges::any_of(layout.displays, [](const core::DisplayBinding& b) {
			return b.IsLearned() && !b.ignored && (b.putBack || !b.learned->empty());
		});
		if (mode == core::DisplayFill::Off && !waiting && a_only.empty()) {
			return out;
		}
		if (Busy()) {
			logger::info("Displays: still putting items up from the last sort; skipped this time");
			return out;
		}
		// "Fill now" (a_only) fills that one display, but the others still reserve what they are made for and
		// their "only" items (DisplaySpot::reserveOnly), so it never takes a plaque's or another rack's item.
		const auto planned = [&](const game::FoundDisplay& d) { return a_only.empty() || std::ranges::find(a_only, d.ref) != a_only.end(); };
		const auto inCell = game::FindDisplays(a_cell);
		auto       found = UsedDisplays(layout, inCell);
		// A shield plaque's slots the layout does not list follow its used one (game::PlaqueBinding): a template that
		// lists only the shield rack, a setup from before plaques were one display.
		std::map<RE::FormID, const core::DisplayBinding*> follows;
		std::set<RE::FormID>                              ignoredPlaques;
		for (const auto& d : inCell) {
			if (!d.plaqueRef || ignoredPlaques.contains(d.plaqueRef)) {
				continue;
			}
			std::vector<game::FoundDisplay> slots;
			std::ranges::copy_if(inCell, std::back_inserter(slots), [&](const game::FoundDisplay& s) { return s.plaqueRef == d.plaqueRef; });
			const bool anyListed = std::ranges::any_of(slots, [&](const game::FoundDisplay& s) {
				const auto ref = RefOf(s.ref);
				return ref && layout.FindDisplay(*ref) != nullptr;
			});
			if (const auto* binding = game::PlaqueBinding(slots, layout)) {
				const auto ref = RefOf(d.ref);
				if (ref && !layout.FindDisplay(*ref) && std::ranges::find(found, d.ref, &game::FoundDisplay::ref) == found.end()) {
					logger::debug("Display: {} follows its shield plaque's entry {}", game::Describe(RE::TESForm::LookupByID(d.ref)), binding->ref.ToString());
					follows[d.ref] = binding;
					found.push_back(d);
				}
			} else if (anyListed) {
				ignoredPlaques.insert(d.plaqueRef);  // turned off in the setup: never auto-use its unlisted slots
			}
		}
		if (mode != core::DisplayFill::Off) {
			// Every display of the cell not listed in the setup is used automatically when its switch is on
			// (core::DisplayInUse; a listed one goes by its entry, so Auto-fill off stays off).
			std::size_t added = 0;
			for (const auto& d : inCell) {
				if (d.plaqueRef && ignoredPlaques.contains(d.plaqueRef)) {
					continue;
				}
				const auto ref = RefOf(d.ref);
				if (ref && core::DisplayAutoUsed(mode, game::FillKindOf(d), d.unique, layout.FindDisplay(*ref) != nullptr) &&
					std::ranges::find(found, d.ref, &game::FoundDisplay::ref) == found.end()) {
					found.push_back(d);
					++added;
				}
			}
			if (added) {
				logger::debug("Displays: {} display{} not in the setup used automatically", added, added == 1 ? "" : "s");
			}
		}
		const auto bindingOf = [&](const game::FoundDisplay& d, const core::FormRef& a_ref) -> const core::DisplayBinding* {
			if (const auto* own = layout.FindDisplay(a_ref)) {
				return own;
			}
			const auto it = follows.find(d.ref);
			return it != follows.end() ? it->second : nullptr;
		};
		// What each display does this time (core::DisplayRoleOf): its own entry, a learned one only by its own (a plaque
		// slot that follows another's entry goes by that entry's Auto-fill, never by what the player placed on another slot).
		std::map<RE::FormID, core::DisplayRole> roles;
		const auto roleOf = [&](const game::FoundDisplay& d) {
			const auto ref = RefOf(d.ref);
			const auto* own = ref ? layout.FindDisplay(*ref) : nullptr;
			const auto* entry = own ? own : ref ? bindingOf(d, *ref) : nullptr;
			const core::DisplayUse use{ entry != nullptr, entry && entry->ignored, own && own->IsLearned(), own && own->putBack };
			return core::DisplayRoleOf(mode, game::FillKindOf(d), d.unique, use, !a_only.empty() && planned(d), manual);
		};
		std::erase_if(found, [&](const game::FoundDisplay& d) {
			const auto role = roleOf(d);
			if (role == core::DisplayRole::Leave) {
				return true;  // a switch left off (a rack slot inside a display case goes by Display cases), or not used
			}
			roles[d.ref] = role;
			// Multi-cell homes (DESIGN §6.7): displays need their 3D and their cell's scripts, so only the ones in
			// the player's cell are filled (a layout entry with `kind` elsewhere in the home waits for its cell).
			if (const auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(d.ref); !ref || ref->GetParentCell() != a_cell) {
				logger::debug("Display: {} waits (not in the player's cell)", game::Describe(RE::TESForm::LookupByID(d.ref)));
				return true;
			}
			if (g_failed.contains(d.ref) && !planned(d)) {
				return true;  // "Fill now" tries its own display again
			}
			if (d.kind != core::DisplayKind::Case && d.kind != core::DisplayKind::Bookshelf) {
				return false;
			}
			// A container the layout uses for storage is a container, not a case or a bookshelf.
			const auto ref = RefOf(d.ref);
			const auto* binding = ref ? layout.FindContainer(*ref) : nullptr;
			return ref && (layout.IsAnyMaster(*ref) || (binding && !binding->ignored));
		});
		if (found.empty()) {
			return out;
		}

		std::set<core::FormRef> shown;
		for (const auto id : game::LooseGear(a_cell)) {
			if (auto r = RefOf(id)) {
				shown.insert(std::move(*r));
			}
		}

		std::map<core::DisplayKind, std::pair<int, int>> counts;  // kind -> (available, empty)
		for (auto& d : found) {
			if (!game::DisplayAvailable(d)) {
				logger::debug("Display: {} is unavailable (not built, disabled, dead or without 3D)", game::Describe(RE::TESForm::LookupByID(d.ref)));
				continue;
			}
			auto ref = RefOf(d.ref);
			if (!ref) {
				continue;
			}
			core::DisplaySpot spot;
			spot.ref = std::move(*ref);
			spot.kind = d.kind;
			spot.rack = d.rack;
			spot.items = Refs(d.items);
			const auto* learned = layout.FindDisplay(spot.ref);
			learned = learned && learned->IsLearned() ? learned : nullptr;
			if (learned) {
				// Learned (core/DisplayLearn.h): nothing but what the player placed, and only to put it back.
				spot.items = core::LearnedTakes(d.kind, spot.items, *learned->learned);
				spot.only = d.kind == core::DisplayKind::Rack || d.kind == core::DisplayKind::Bookshelf || d.kind == core::DisplayKind::Mannequin;
			} else if (const auto* binding = bindingOf(d, spot.ref)) {
				spot.categories = binding->categories;  // a plaque slot that follows another's entry: its categories only
				// "only": nothing but its items (which may all be missing: it then waits). A mannequin's chosen set decides instead.
				spot.only = binding->only && !binding->items.empty() && !follows.contains(d.ref) &&
				            (d.kind == core::DisplayKind::Rack || d.kind == core::DisplayKind::Bookshelf ||
								(d.kind == core::DisplayKind::Mannequin && !binding->set));
			}
			spot.full = game::DisplayFull(d);
			if (d.kind == core::DisplayKind::Bookshelf) {
				const auto state = game::BookshelfStateOf(d);
				spot.room = core::BookshelfRoom(state);
				spot.full = spot.room <= 0;
				logger::debug("Display: {} takes {} more book{} (its script counts {} of {}; {} markers, {} inside)",
					game::Describe(RE::TESForm::LookupByID(d.ref)), spot.room, spot.room == 1 ? "" : "s", state.counted, state.capacity, state.markers,
					state.inside);
			}
			if (d.kind == core::DisplayKind::Rack && !spot.full) {
				auto fit = game::RackFitOf(d);
				spot.crossbows = fit.crossbows;
				for (const auto& [rack, form] : g_refused) {
					if (rack == d.ref) {
						if (auto* object = RE::TESForm::LookupByID<RE::TESBoundObject>(form)) {
							fit.refuses.push_back(object);
						}
					}
				}
				spot.refuses = Refs(fit.refuses);
			}
			const auto holds = game::DisplayHolds(d);
			spot.holds = Refs(holds);
			if (const auto* binding = layout.FindDisplay(spot.ref); !learned && binding && binding->set && d.kind == core::DisplayKind::Mannequin) {
				game::ApplyChosenSet(spot, *binding, a_stocks, holds);  // only that set, as its pieces arrive
			} else if (spot.only && d.kind == core::DisplayKind::Mannequin) {
				for (auto* h : holds) {  // its items fill the slots it leaves free, like a chosen set
					if (const auto* armor = h ? h->As<RE::TESObjectARMO>() : nullptr) {
						spot.worn |= armor->GetSlotMask().underlying();
					}
				}
			}
			shown.insert(spot.holds.begin(), spot.holds.end());
			spot.reserveOnly = !planned(d) || roles[d.ref] == core::DisplayRole::Reserve;
			if (spot.full && !spot.reserveOnly) {
				const auto why = d.kind == core::DisplayKind::Rack      ? "something is on the rack" :
				                 d.kind == core::DisplayKind::Mannequin ? "it wears something" :
				                 d.kind == core::DisplayKind::Bookshelf ? "no room for another book" :
				                 d.kind == core::DisplayKind::Case      ? "it holds all its items" :
				                                                          "its item is placed";
				logger::debug("Display: {} takes nothing ({})", game::Describe(RE::TESForm::LookupByID(d.ref)), why);
			}
			if (!spot.reserveOnly) {
				auto& [n, empty] = counts[d.kind];
				++n;
				empty += spot.full ? 0 : 1;
			}
			out.spots.push_back(std::move(spot));
			out.found.push_back(d);
		}
		out.stocks = std::move(a_stocks);
		// Let empty dedicated plaques/cases pull their matching books off auto-managed bookshelves (plaqueOnly: never
		// shuffled onto another shelf, and the source shelf refreshes afterward).
		if (a_stacks) {
			std::set<core::FormRef> plaqueWants;
			for (const auto& spot : out.spots) {
				if ((spot.kind != core::DisplayKind::Item && spot.kind != core::DisplayKind::Case) || spot.reserveOnly ||
					(spot.kind == core::DisplayKind::Item && spot.full)) {
					continue;
				}
				for (const auto& form : spot.items) {
					if (std::ranges::find(spot.holds, form) == spot.holds.end()) {
						plaqueWants.insert(form);
					}
				}
			}
			if (!plaqueWants.empty()) {
				for (const auto& d : inCell) {
					if (d.kind != core::DisplayKind::Bookshelf || !game::DisplayAvailable(d)) {
						continue;
					}
					const auto ref = RefOf(d.ref);
					if (!ref || layout.IsAnyMaster(*ref)) {
						continue;
					}
					if (const auto* cb = layout.FindContainer(*ref); cb && !cb->ignored) {
						continue;
					}
					if (const auto* db = layout.FindDisplay(*ref); db && (db->IsLearned() || db->only || db->ignored)) {
						continue;
					}
					auto* shelfRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(d.ref);
					if (!shelfRef) {
						continue;
					}
					for (auto& item : game::SnapshotInventory(shelfRef, *a_stacks)) {
						if (item.count > 0 && item.type == core::ItemType::Book && plaqueWants.contains(item.form)) {
							core::DisplayStock s{ core::ContainerRef(*ref), std::move(item), item.count };
							s.plaqueOnly = true;
							out.stocks.push_back(std::move(s));
							out.sourceShelves.try_emplace(d.ref, d);
						}
					}
				}
			}
		}
		// A plain copy beside a tempered, enchanted, renamed or worn one of the same item never goes on a display
		// (Job::Movable): leave it out of the plan, or the sort would reserve it for a display that then refuses it, and
		// it would stay where it is on every Deposit.
		if (a_stacks) {
			std::set<std::pair<RE::FormID, const RE::TESBoundObject*>> mixed;  // (holder, item) with a special copy
			for (std::uint32_t id = 1; id <= a_stacks->Size(); ++id) {
				if (const auto* stack = a_stacks->Find(id); stack && game::IsDistinctExtraList(stack->extra)) {
					mixed.emplace(stack->owner, stack->object);
				}
			}
			std::erase_if(out.stocks, [&](const core::DisplayStock& a_stock) {
				const auto* stack = a_stacks->Find(a_stock.item.stackId);
				if (!stack || stack->extra || !mixed.contains({ stack->owner, stack->object })) {
					return false;
				}
				logger::debug("Display: {} from {} is not offered to displays (a tempered, enchanted, renamed or worn copy shares it)",
					a_stock.item.name, a_stock.from.ToString());
				return true;
			});
		}
		const bool needCats = std::ranges::any_of(out.spots, [](const core::DisplaySpot& a_spot) {
			return !a_spot.categories.empty() || a_spot.kind == core::DisplayKind::Bookshelf;
		});
		if (needCats) {
			const auto& categories = home::Store::Get().Categories();
			const bool  hasShelf = std::ranges::any_of(out.spots, [](const core::DisplaySpot& a_spot) { return a_spot.kind == core::DisplayKind::Bookshelf; });
			for (auto& stock : out.stocks) {
				stock.categories = categories.MatchAll(stock.item);
				if (hasShelf && !stock.plaqueOnly && stock.item.type == core::ItemType::Book) {
					std::optional<core::Claim> best;
					for (const auto& c : layout.containers) {
						if (!home::IsActiveStorageContainer(layout, c)) {
							continue;
						}
						if (const auto claim = core::BindingClaim(c.categories, c.forms, stock.item.form, stock.categories, false); claim && (!best || *claim > *best)) {
							best = *claim;
						}
					}
					if (const auto it = layout.learned.find(stock.item.form); it != layout.learned.end()) {
						const auto* lc = layout.FindContainer(it->second);
						if (lc && home::IsActiveStorageContainer(layout, *lc)) {
							best = core::Claim::ItemClaim();
						}
					}
					stock.containerClaim = best;
				}
			}
		}
		std::vector<core::ShelfMiss> misses;
		out.plan = core::PlanDisplays(out.spots, out.stocks, shown, spdlog::should_log(spdlog::level::debug) ? &misses : nullptr);

		std::string summary;
		for (const auto& [kind, n] : counts) {
			summary += std::format("{}{} {} ({} empty)", summary.empty() ? "" : ", ", n.first, core::DisplayKindName(kind), n.second);
		}
		logger::info("Displays in {}{}: {}; {} item{} to put up", a_home.name,
			mode == core::DisplayFill::All ? ""s : mode == core::DisplayFill::Off ? " (no auto-fill)"s : " (only " + FillKindsText(mode) + ")",
			summary.empty() ? "none usable" : summary, out.plan.size(), out.plan.size() == 1 ? "" : "s");
		for (const auto& a : out.plan) {
			const auto& stock = out.stocks[a.stock];
			logger::debug("Display plan: {} [{}] from {} -> {} ({})", stock.item.name, stock.item.form.ToString(), stock.from.ToString(),
				game::Describe(RE::TESForm::LookupByID(out.found[a.spot].ref)), core::DisplayKindName(out.found[a.spot].kind));
		}
		for (const auto& m : misses) {  // why a book went on no shelf (core::BookshelfRefusal, the shelves' rules)
			const auto& stock = out.stocks[m.stock];
			logger::debug("Display: no shelf takes {} [{}] from {}: {}", stock.item.name, stock.item.form.ToString(), stock.from.ToString(), m.why);
		}
		return out;
	}

	bool Fill(RE::FormID a_cellId, const Prepared& a_prepared, const game::StackTable& a_stacks)
	{
		if (a_prepared.plan.empty() || Busy()) {
			return false;
		}
		watch::Ours("fill");  // Dova Stash's own change: never learned as the player's
		std::vector<Step> steps;
		for (const auto& a : a_prepared.plan) {
			const auto& stock = a_prepared.stocks[a.stock];
			const auto* stack = a_stacks.Find(stock.item.stackId);
			if (!stack || !stack->object) {
				logger::warn("Display skipped: unknown stack {} ({})", stock.item.stackId, stock.item.form.ToString());
				continue;
			}
			Step s;
			s.display = a_prepared.found[a.spot];
			s.stack = *stack;
			s.item = stock.item.name;
			s.pivot = core::RackPivot(stock.item);
			steps.push_back(std::move(s));
		}
		if (steps.empty()) {
			return false;
		}
		g_busy = true;
		std::make_shared<Job>(a_cellId, std::move(steps), a_prepared.sourceShelves)->Start();
		return true;
	}
}
