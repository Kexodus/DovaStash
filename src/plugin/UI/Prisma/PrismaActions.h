#pragma once

// The page's `act` messages (docs/PRISMA-UI.md §6) onto Controller actions. Main thread. Each message carries the
// cell id the card was opened for and the ref it is about; the Controller re-validates both, as for every other UI.

#include <nlohmann/json.hpp>

namespace dova::ui::prisma
{
	void Dispatch(const nlohmann::json& a_message);
}
