#include "UI/DisplayMenu.h"

#include "Home/Store.h"

namespace dova::ui
{
	std::vector<std::string> DisplayCategoryChoices(const core::DisplayFit& a_fit)
	{
		return core::DisplayCategoryChoices(home::Store::Get().Categories(), a_fit);
	}

	std::vector<std::string> DisplayCategoryChoices(std::span<const core::DisplayFit> a_fits)
	{
		return core::DisplayCategoryChoices(home::Store::Get().Categories(), a_fits);
	}
}
