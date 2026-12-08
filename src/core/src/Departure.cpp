#include "dova/core/Departure.h"

namespace dova::core
{
	std::optional<FormRef> DepartureWatch::Moved(const CellVisit& a_now)
	{
		if (a_now.home && a_now.home == _home) {
			_visited = _visited || a_now.loaded;  // another cell of the same home, or the same one now loaded
			return std::nullopt;
		}
		std::optional<FormRef> left;
		if (Visited()) {
			left = _home;
		}
		_home = a_now.home;
		_visited = a_now.home.has_value() && a_now.loaded;
		return left;
	}

	void DepartureWatch::Reset() noexcept
	{
		_home.reset();
		_visited = false;
	}

	DoorExit JudgeDoorExit(const DoorTarget& a_target) noexcept
	{
		if (!a_target.placed) {
			return DoorExit::Unknown;
		}
		if (a_target.inHome) {
			return DoorExit::Stays;
		}
		if (a_target.interior || !a_target.unplacedExterior) {
			return DoorExit::Leaves;
		}
		return DoorExit::Unknown;  // an exterior door, and the home has an exterior cell that may be where it stands
	}

	std::string_view DoorExitName(DoorExit a_exit) noexcept
	{
		switch (a_exit) {
		case DoorExit::Stays:
			return "stays in the home";
		case DoorExit::Leaves:
			return "leaves the home";
		case DoorExit::Unknown:
			return "may stay in the home";
		default:
			return "?";
		}
	}
}
