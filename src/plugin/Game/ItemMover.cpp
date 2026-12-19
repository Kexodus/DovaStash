#include "Game/ItemMover.h"

#include "Game/Eligibility.h"
#include "Game/FormUtil.h"

namespace dova::game
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		constexpr auto kSuppressGrace = std::chrono::milliseconds(750);
		constexpr auto kReturnWindow = std::chrono::seconds(5);

		std::atomic<int>                g_suppressDepth{ 0 };
		std::atomic<Clock::rep>         g_suppressUntil{ 0 };
		std::atomic<Clock::rep>         g_lastStoreUntil{ 0 };
		std::recursive_mutex            g_moveLock;
		// Objects for which the engine took a special copy for a plain move: their plain copies stay beside a special
		// copy for the rest of the session. Per object, so one surprise does not stop every other item.
		std::mutex           g_plainLock;
		std::set<RE::FormID> g_plainUnsafe;

		bool PlainUnsafe(RE::FormID a_object)
		{
			std::scoped_lock lock(g_plainLock);
			return g_plainUnsafe.contains(a_object);
		}

		struct Stored
		{
			RE::FormID        object;
			RE::FormID        container;
			Clock::time_point when;
		};
		std::mutex           g_returnLock;
		std::vector<Stored>  g_stored;   // our recent moves into containers (kReturnWindow)
		std::set<RE::FormID> g_returns;  // objects that came back (this session)

		// Records a move of ours. A later container -> player change of the same object only counts as a
		// return when it undoes a store, never when it follows one of our own retrieves.
		void NoteMove(RE::FormID a_object, RE::FormID a_from, RE::FormID a_to)
		{
			const auto       now = Clock::now();
			std::scoped_lock lock(g_returnLock);
			std::erase_if(g_stored, [&](const Stored& s) {
				return now - s.when > kReturnWindow || (s.object == a_object && (s.container == a_to || s.container == a_from));
			});
			if (a_to != kPlayerRefID) {
				g_stored.push_back(Stored{ a_object, a_to, now });
				g_lastStoreUntil.store((now + kReturnWindow).time_since_epoch().count(), std::memory_order_relaxed);
			}
		}

		void NoteMovesBatch(std::span<const std::tuple<RE::FormID, RE::FormID, RE::FormID>> a_moves)
		{
			if (a_moves.empty()) {
				return;
			}
			const auto       now = Clock::now();
			std::scoped_lock lock(g_returnLock);
			std::erase_if(g_stored, [&](const Stored& s) { return now - s.when > kReturnWindow; });
			bool anyStore = false;
			for (const auto& [obj, from, to] : a_moves) {
				std::erase_if(g_stored, [&](const Stored& s) {
					return s.object == obj && (s.container == to || s.container == from);
				});
				if (to != kPlayerRefID) {
					g_stored.push_back(Stored{ obj, to, now });
					anyStore = true;
				}
			}
			if (anyStore) {
				g_lastStoreUntil.store((now + kReturnWindow).time_since_epoch().count(), std::memory_order_relaxed);
			}
		}

		using ListCounts = std::vector<std::pair<RE::ExtraDataList*, std::int32_t>>;

		ListCounts Counts(const std::vector<RE::ExtraDataList*>& a_lists)
		{
			ListCounts out;
			for (auto* x : a_lists) {
				out.emplace_back(x, x->GetCount());
			}
			return out;
		}

		// After a plain move: every extra-data stack that was in the source must still be there, as large.
		bool SpecialCopiesStayed(RE::TESObjectREFR* a_source, RE::TESBoundObject* a_object, const ListCounts& a_before)
		{
			return std::ranges::all_of(a_before, [&](const auto& a_entry) {
				const auto live = FindLiveStack(a_source, a_object, a_entry.first);
				return live.found && live.count >= a_entry.second;
			});
		}

		// The engine took an extra-data copy for a plain move: moves every extra-data stack that is new (or
		// grew) in the target back to the source. Re-queries live SpecialStacks each step so mutating the target
		// never dereferences a stale ExtraDataList*. If a worn/favorited-only copy had its extra flags stripped on
		// container entry (so no new SpecialStack exists in target), returns `a_missing` plain copies instead.
		std::int32_t PutBack(RE::TESObjectREFR* a_source, RE::TESObjectREFR* a_target, RE::TESBoundObject* a_object, const ListCounts& a_targetBefore,
			std::int32_t a_missing)
		{
			std::int32_t                 back = 0;
			const auto                   reason = a_source->GetFormID() == kPlayerRefID ? RE::ITEM_REMOVE_REASON::kRemove : RE::ITEM_REMOVE_REASON::kStoreInContainer;
			std::set<RE::ExtraDataList*> handled;
			for (;;) {
				RE::ExtraDataList* next = nullptr;
				std::int32_t       extra = 0;
				for (auto* x : SpecialStacks(a_target, a_object)) {
					if (handled.contains(x)) {
						continue;
					}
					const auto it = std::ranges::find_if(a_targetBefore, [x](const auto& a_entry) { return a_entry.first == x; });
					const auto diff = x->GetCount() - (it != a_targetBefore.end() ? it->second : 0);
					if (diff > 0) {
						next = x;
						extra = diff;
						break;
					}
				}
				if (!next) {
					break;
				}
				handled.insert(next);
				a_target->RemoveItem(a_object, extra, reason, next, a_source);
				back += extra;
			}
			// Worn/hotkey-only copies lose their extra list on entering a container: return plain copies if still short.
			if (back < a_missing) {
				const auto want = a_missing - back;
				const auto livePlain = FindLiveStack(a_target, a_object, nullptr);
				const auto take = std::min(want, livePlain.found ? livePlain.count : 0);
				if (take > 0) {
					a_target->RemoveItem(a_object, take, reason, nullptr, a_source);
					back += take;
				}
			}
			return back;
		}

		// "Health, Ownership": the extra data types of special stacks (which kind of copy the engine took).
		std::string ExtraTypes(const std::vector<RE::ExtraDataList*>& a_lists)
		{
			std::set<std::string> names;
			for (auto* x : a_lists) {
				for (const auto& data : *x) {
					if (data.GetType() != RE::ExtraDataType::kCount) {
						names.insert(std::format("0x{:02X}", static_cast<std::uint32_t>(data.GetType())));
					}
				}
			}
			std::string out;
			for (const auto& n : names) {
				out += (out.empty() ? "" : ", ") + n;
			}
			return out;
		}

		std::string EndpointName(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return "<none>";
			}
			return a_ref->GetFormID() == kPlayerRefID ? "<player>" : Describe(a_ref);
		}
	}

	void ItemMover::BeginSuppress() noexcept
	{
		++g_suppressDepth;
	}

	void ItemMover::EndSuppress() noexcept
	{
		g_suppressUntil = (Clock::now() + kSuppressGrace).time_since_epoch().count();
		--g_suppressDepth;
	}

	bool ItemMover::Moving() noexcept
	{
		return g_suppressDepth.load() > 0;
	}

	bool ItemMover::IsSuppressing() noexcept
	{
		return g_suppressDepth.load() > 0 || Clock::now().time_since_epoch().count() < g_suppressUntil.load();
	}

	bool ItemMover::IsSuppressingMoveTo(RE::FormID a_container, RE::FormID a_object)
	{
		if (g_suppressDepth.load() > 0) {
			return true;
		}
		const auto       now = Clock::now();
		std::scoped_lock lock(g_returnLock);
		return std::ranges::any_of(g_stored, [&](const Stored& s) {
			return s.container == a_container && s.object == a_object && now - s.when <= kSuppressGrace;
		});
	}

	void ItemMover::NoteStored(RE::FormID a_object, RE::FormID a_container)
	{
		if (a_object != 0 && a_container != 0 && a_container != kPlayerRefID) {
			NoteMove(a_object, 0, a_container);
		}
	}

	bool ItemMover::NoteReturned(RE::FormID a_object, RE::FormID a_container)
	{
		const auto       now = Clock::now();
		std::scoped_lock lock(g_returnLock);
		const auto       it = std::ranges::find_if(g_stored, [&](const Stored& s) {
			return s.object == a_object && s.container == a_container && now - s.when <= kReturnWindow;
		});
		if (it == g_stored.end()) {
			return false;
		}
		g_stored.erase(it);
		return g_returns.insert(a_object).second;
	}

	bool ItemMover::Returns(RE::FormID a_object)
	{
		std::scoped_lock lock(g_returnLock);
		return g_returns.contains(a_object);
	}

	void ItemMover::NoteTaken(RE::FormID a_object, RE::FormID a_from)
	{
		NoteMove(a_object, a_from, kPlayerRefID);
	}

	bool ItemMover::HasRecentStores() noexcept
	{
		const auto until = g_lastStoreUntil.load(std::memory_order_relaxed);
		return until != 0 && Clock::now().time_since_epoch().count() <= until;
	}

	bool ItemMover::IsPlainUnsafe(RE::FormID a_object)
	{
		return PlainUnsafe(a_object);
	}

	void ItemMover::Reset()
	{
		g_suppressUntil.store(0, std::memory_order_relaxed);
		g_lastStoreUntil.store(0, std::memory_order_relaxed);
		{
			std::scoped_lock lock(g_plainLock);
			g_plainUnsafe.clear();
		}
		{
			std::scoped_lock lock(g_returnLock);
			g_stored.clear();
			g_returns.clear();
		}
	}

	std::unique_lock<std::recursive_mutex> ItemMover::AcquireMoveLock()
	{
		return std::unique_lock<std::recursive_mutex>(g_moveLock);
	}

	MoveReport ItemMover::Execute(std::span<const core::Move> a_moves, const StackTable& a_stacks, const EndpointResolver& a_resolve)
	{
		MoveReport report;
		if (a_moves.empty()) {
			return report;
		}

		auto moveLock = AcquireMoveLock();
		BeginSuppress();
		struct Guard
		{
			~Guard() { ItemMover::EndSuppress(); }
		} guard;

		const bool debugLog = spdlog::should_log(spdlog::level::debug);
		std::vector<std::tuple<RE::FormID, RE::FormID, RE::FormID>> recordedMoves;
		recordedMoves.reserve(a_moves.size());

		// Extra-data stacks first: a plain-remainder move (RemoveItem with no extra list) lets the engine
		// pick which copies leave, so it must only run once no special copy of that object is left behind
		// by an earlier move in this batch (see the guard below).
		std::vector<const core::Move*> ordered;
		ordered.reserve(a_moves.size());
		for (const auto& move : a_moves) {
			ordered.push_back(&move);
		}
		std::ranges::stable_partition(ordered, [&](const core::Move* a_move) {
			const auto* s = a_stacks.Find(a_move->stackId);
			return s && s->extra != nullptr;
		});

		for (const auto* movePtr : ordered) {
			const auto& move = *movePtr;
			const auto* stack = a_stacks.Find(move.stackId);
			if (!stack || !stack->object || move.count <= 0) {
				logger::warn("Move skipped: unknown stack {} ({})", move.stackId, move.form.ToString());
				++report.skipped;
				continue;
			}

			auto* source = a_resolve(move.from);
			auto* target = a_resolve(move.to);
			if (!source || !target || source == target) {
				logger::warn("Move skipped: endpoint unavailable ({} -> {}) for {}", move.from.ToString(), move.to.ToString(), Describe(stack->object));
				++report.skipped;
				continue;
			}
			if (source->GetFormID() != stack->owner) {
				logger::error("Move skipped: stack {} belongs to {:08X}, not to source {}", move.stackId, stack->owner, EndpointName(source));
				++report.skipped;
				continue;
			}

			// Re-validate against the live inventory. Never move what we cannot positively find.
			const auto live = FindLiveStack(source, stack->object, stack->extra);
			if (!live.found || live.count < move.count) {
				logger::warn("Move skipped: {} x{} no longer in {} (live count {})", Describe(stack->object), move.count, EndpointName(source), live.count);
				++report.skipped;
				continue;
			}
			if (live.isProtected) {
				logger::info("Move skipped: {} is worn, favorited or a quest item", Describe(stack->object));
				++report.skipped;
				continue;
			}

			// Plain-remainder move (RemoveItem with no extra list) while extra-data copies of the object stay in
			// the source (worn, kept, tempered...; the ones that were leaving moved earlier in this batch). The
			// engine takes plain copies first, as the container menu does: checked after the move.
			ListCounts  specialBefore;
			ListCounts  targetSpecialBefore;
			std::string specialTypes;
			if (!stack->extra) {
				if (const auto special = SpecialStacks(source, stack->object); !special.empty()) {
					if (PlainUnsafe(stack->object->GetFormID())) {
						logger::info("Move skipped: {} x{} left in {} because a tempered, enchanted, renamed or worn copy of it stays there",
							Describe(stack->object), move.count, EndpointName(source));
						++report.skipped;
						continue;
					}
					specialBefore = Counts(special);
					specialTypes = ExtraTypes(special);
					targetSpecialBefore = Counts(SpecialStacks(target, stack->object));
				}
			}

			const auto sourceBefore = LiveCount(source, stack->object);
			const auto targetBefore = LiveCount(target, stack->object);

			if (stack->extra) {
				ClearSpuriousOwner(stack->extra, debugLog ? Describe(stack->object) : std::string_view{});
			}

			const auto reason = target->GetFormID() == kPlayerRefID ? RE::ITEM_REMOVE_REASON::kRemove : RE::ITEM_REMOVE_REASON::kStoreInContainer;
			source->RemoveItem(stack->object, move.count, reason, stack->extra, target);

			std::int32_t putBack = 0;
			if (!specialBefore.empty() && !SpecialCopiesStayed(source, stack->object, specialBefore)) {
				{
					std::scoped_lock lock(g_plainLock);
					g_plainUnsafe.insert(stack->object->GetFormID());
				}
				std::int32_t missing = 0;
				for (const auto& [x, count] : specialBefore) {
					const auto liveAfter = FindLiveStack(source, stack->object, x);
					const auto stayed = liveAfter.found ? liveAfter.count : 0;
					if (stayed < count) {
						missing += count - stayed;
					}
				}
				putBack = PutBack(source, target, stack->object, targetSpecialBefore, std::min(missing, move.count));
				const auto text = std::format("Move of plain {} x{} {} -> {} took a tempered, enchanted, renamed or worn copy (extra data {}); put {} back. "
											  "Plain copies of it next to such a copy stay where they are for the rest of this session.",
					Describe(stack->object), move.count, EndpointName(source), EndpointName(target), specialTypes, putBack);
				if (SpecialCopiesStayed(source, stack->object, specialBefore)) {
					logger::warn("{}", text);  // every special copy is back where it was
				} else {
					++report.errors;
					logger::error("{}", text);
				}
			}

			const auto sourceAfter = LiveCount(source, stack->object);
			const auto targetAfter = LiveCount(target, stack->object);
			const auto removed = sourceBefore - sourceAfter;
			const auto added = targetAfter - targetBefore;

			if (removed != move.count - putBack || added != move.count - putBack) {
				++report.errors;
				logger::error("Move mismatch: {} x{} {} -> {}: source {} -> {}, target {} -> {}",
					Describe(stack->object), move.count, EndpointName(source), EndpointName(target), sourceBefore, sourceAfter, targetBefore, targetAfter);
			}
			if (added > 0) {
				recordedMoves.emplace_back(stack->object->GetFormID(), source->GetFormID(), target->GetFormID());
				report.items += added;
				++report.stacks;
				report.targets.insert(target->GetFormID());
				report.sources.insert(source->GetFormID());
			} else {
				++report.skipped;
			}
			if (debugLog) {
				logger::debug("Moved {} x{} ({}) {} -> {}", Describe(stack->object), move.count,
					stack->extra ? "extra stack" : specialBefore.empty() ? "plain" : "plain, beside a special copy",
					EndpointName(source), EndpointName(target));
			}
		}

		NoteMovesBatch(recordedMoves);

		logger::info("ItemMover: moved {} items in {} stacks from {} to {} containers ({} skipped, {} errors)",
			report.items, report.stacks, report.sources.size(), report.targets.size(), report.skipped, report.errors);
		return report;
	}
}
