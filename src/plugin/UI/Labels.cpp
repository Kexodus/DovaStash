#include "UI/Labels.h"

#include "Game/FormUtil.h"
#include "Home/Store.h"

namespace dova::ui
{
	namespace
	{
		std::string Capitalize(std::string a_text)
		{
			if (!a_text.empty() && a_text[0] >= 'a' && a_text[0] <= 'z') {
				a_text[0] = static_cast<char>(a_text[0] - 'a' + 'A');
			}
			return a_text;
		}
	}

	std::string CategoryName(std::string_view a_id)
	{
		const auto  categories = home::Store::Get().CategoriesSnapshot();
		const auto* cat = categories ? categories->Find(a_id) : nullptr;
		return cat && !cat->name.empty() ? cat->name : Capitalize(std::string(a_id));
	}

	std::string PatternLabel(std::string_view a_pattern)
	{
		if (a_pattern == "*") {
			return "Everything";
		}
		if (a_pattern.ends_with(".*")) {
			return "All " + CategoryName(a_pattern.substr(0, a_pattern.size() - 2));
		}
		return CategoryName(a_pattern);
	}

	std::string PatternShortLabel(std::string_view a_pattern)
	{
		if (a_pattern == "*") {
			return "Everything";
		}
		if (a_pattern.ends_with(".*")) {
			a_pattern.remove_suffix(2);
		}
		return CategoryName(a_pattern);
	}

	ContainerRole DescribeContainer(RE::TESObjectREFR* a_ref)
	{
		ContainerRole role;
		auto          home = home::HomeRegistry::Get().Display();
		// Any cell of the home: the hotkey also takes a container across the border of a loaded area (DESIGN §6.7).
		if (!a_ref || !home || !home->layout || a_ref->GetParentCell() == nullptr || !home->InHome(a_ref->GetParentCell()->GetFormID())) {
			return role;
		}
		role.home = home;
		const auto ref = game::ToFormRef(a_ref);
		if (!ref) {
			return role;
		}
		const auto& layout = *home->layout;
		if (layout.IsAnyMaster(*ref)) {  // the home's master or an area's (cells[].master): an inbox either way
			role.kind = ContainerRole::Kind::Master;
			return role;
		}
		for (const auto& [item, container] : layout.learned) {
			if (container == *ref) {
				++role.learned;
			}
		}
		if (const auto it = home->learnedCategories.find(*ref); it != home->learnedCategories.end()) {
			role.learnedCategories = &it->second;
		}
		role.binding = layout.FindContainer(*ref);
		if (!role.binding) {
			role.kind = ContainerRole::Kind::Unmanaged;
		} else if (role.binding->ignored) {
			role.kind = ContainerRole::Kind::Ignored;
		} else {
			role.kind = ContainerRole::Kind::Bound;
		}
		return role;
	}

	std::string RoleSummary(const ContainerRole& a_role, std::size_t a_maxPatterns)
	{
		switch (a_role.kind) {
		case ContainerRole::Kind::Master:
			return "Master";
		case ContainerRole::Kind::Bound:
			{
				const auto& patterns = a_role.binding->categories;
				std::string out;
				const auto  shown = std::min(patterns.size(), a_maxPatterns);
				for (std::size_t i = 0; i < shown; ++i) {
					out += (i == 0 ? "" : ", ") + PatternShortLabel(patterns[i]);
				}
				if (patterns.size() > shown) {
					out += std::format(" +{}", patterns.size() - shown);
				}
				if (a_role.binding->sell) {
					return out.empty() ? "Sell"s : "Sell: " + out;  // the sell chest says so first ("Chest (Sell: Clutter)")
				}
				if (out.empty() && a_role.learned > 0) {
					// Learned items only: where they belong ("Books, learned"), else how many there are.
					const auto* learned = a_role.learnedCategories;
					if (learned && !learned->empty()) {
						const auto shownLearned = std::min(learned->size(), a_maxPatterns);
						for (std::size_t i = 0; i < shownLearned; ++i) {
							out += (i == 0 ? "" : ", ") + CategoryName((*learned)[i].first);
						}
						if (learned->size() > shownLearned) {
							out += std::format(" +{}", learned->size() - shownLearned);
						}
						out += ", learned";
					} else {
						out = std::format("{} learned item{}", a_role.learned, a_role.learned == 1 ? "" : "s");
					}
				}
				return out;
			}
		default:
			return {};
		}
	}
}
