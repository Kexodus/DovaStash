#include "UI/ArmorSetMenu.h"

#include "Controller.h"
#include "Game/ArmorIndex.h"
#include "Game/Displays.h"
#include "Game/FormUtil.h"

namespace dova::ui
{
	namespace
	{
		std::string MannequinName(RE::TESObjectREFR* a_ref)
		{
			return game::DisplayName(a_ref, core::DisplayKind::Mannequin);
		}

		const core::DisplayBinding* FindBinding(RE::FormID a_cellId, const core::FormRef& a_mannequin)
		{
			auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
			return home && home->layout ? home->layout->FindDisplay(a_mannequin) : nullptr;
		}
	}

	std::string ArmorSetSummary(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		const auto* binding = FindBinding(a_cellId, a_mannequin);
		if (!binding || !binding->set) {
			return "Auto";
		}
		return game::SetName(*game::GetArmorIndex(), *binding->set);
	}

	bool HasChosenArmorSet(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		const auto* binding = FindBinding(a_cellId, a_mannequin);
		return binding && binding->set.has_value();
	}

	std::size_t CustomOutfitCount(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		const auto* binding = FindBinding(a_cellId, a_mannequin);
		if (!binding || binding->set || !binding->only) {
			return 0;
		}
		return binding->items.size();
	}

	bool MannequinHasArmor(const core::FormRef& a_mannequin)
	{
		auto*      ref = game::LookupRef(a_mannequin);
		const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
		return found && found->kind == core::DisplayKind::Mannequin && !game::DisplayHolds(*found).empty();
	}

	void ChooseArmorSet(RE::FormID a_cellId, const core::FormRef& a_mannequin, std::optional<core::FormRef> a_set)
	{
		auto& registry = home::HomeRegistry::Get();
		auto* home = registry.CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Controller::Get().Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto*      ref = game::LookupRef(a_mannequin);
		const auto name = MannequinName(ref);
		auto*      binding = home->layout->FindDisplay(a_mannequin);
		if (binding && binding->ignored) {
			// Turned off by the player (Stop using): a set does not turn it back on.
			logger::info("Mannequin {} in {}: set not chosen (not used)", game::Describe(ref), home->name);
			Controller::Get().Notify(std::format("Dova Stash: {} isn't used", name), true);
			return;
		}
		if (!binding) {
			// Not in the layout yet: used first, with every check Use makes (a mannequin script, alive, built).
			Controller::Get().SetDisplayUsed(a_cellId, a_mannequin, true);
			home = registry.CurrentIf(a_cellId);
			binding = home && home->layout ? home->layout->FindDisplay(a_mannequin) : nullptr;
			if (!binding || binding->ignored) {
				return;  // refused: SetDisplayUsed said why
			}
		}
		const auto index = game::GetArmorIndex();
		const auto set = a_set ? game::SetOf(*index, *a_set) : std::nullopt;
		if (set) {
			binding->set = index->sets[*set].id;  // a set is written as its id (its first body piece)
		} else {
			binding->set = a_set;  // Auto, or a set that is not loaded (kept as it is)
		}
		// Switching to a specific set or Auto clears learned mode and any remembered custom outfit; a specific set also clears categories.
		core::ForgetLearnedDisplay(*binding);
		binding->only = false;
		binding->items.clear();
		binding->unparsedItems.clear();
		binding->outfit.clear();
		if (binding->set) {
			binding->categories.clear();
		}
		registry.Save(*home);

		const bool inCell = ref && ref->GetParentCell() && ref->GetParentCell()->GetFormID() == a_cellId;
		if (!binding->set) {
			logger::info("Mannequin {} in {}: picks its own set (Auto)", game::Describe(ref), home->name);
			Controller::Get().Notify(Notice::Dress, std::format("Dova Stash: {} picks its own set", name));
			if (inCell) {
				Controller::Get().RedressMannequin(a_cellId, a_mannequin);
			}
			return;
		}
		const auto setName = game::SetName(*index, *binding->set);
		logger::info("Mannequin {} in {}: wears {} ({})", game::Describe(ref), home->name, setName, binding->set->ToString());
		Controller::Get().Notify(Notice::Dress, std::format("Dova Stash: {} set to {}", name, setName));
		if (inCell) {
			Controller::Get().RedressMannequin(a_cellId, a_mannequin);
		}
	}
}
