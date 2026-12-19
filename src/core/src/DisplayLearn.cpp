#include "dova/core/DisplayLearn.h"

#include <algorithm>

namespace dova::core
{
	std::vector<FormRef> DisplayContents(std::vector<FormRef> a_forms)
	{
		std::ranges::sort(a_forms);
		return a_forms;
	}

	bool ChangedByHand(const std::optional<std::vector<FormRef>>& a_before, const std::optional<std::vector<FormRef>>& a_after)
	{
		if (!a_before || !a_after) {
			return false;
		}
		return DisplayContents(*a_before) != DisplayContents(*a_after);
	}

	bool AddedByHand(const std::optional<std::vector<FormRef>>& a_before, const std::optional<std::vector<FormRef>>& a_after)
	{
		if (!a_before || !a_after) {
			return false;
		}
		auto before = DisplayContents(*a_before);
		for (const auto& form : *a_after) {
			if (const auto it = std::ranges::find(before, form); it != before.end()) {
				before.erase(it);
			} else {
				return true;  // `form` has a higher count in `a_after` than in `a_before`
			}
		}
		return false;
	}

	bool CanLearnDisplay(DisplayKind a_kind, std::span<const FormRef> a_contents) noexcept
	{
		return !a_contents.empty() || (a_kind != DisplayKind::Rack && a_kind != DisplayKind::Item);
	}

	bool LearnDisplay(DisplayBinding& a_entry, DisplayKind a_kind, std::vector<FormRef> a_contents)
	{
		if (!CanLearnDisplay(a_kind, a_contents)) {
			return false;
		}
		auto contents = DisplayContents(std::move(a_contents));
		const bool same = a_entry.learned && *a_entry.learned == contents && a_entry.unparsedLearned.empty() && !a_entry.putBack && !a_entry.ignored;
		a_entry.learned = std::move(contents);
		a_entry.unparsedLearned.clear();
		a_entry.putBack = false;
		a_entry.ignored = false;
		return !same;
	}

	bool ForgetLearnedDisplay(DisplayBinding& a_entry)
	{
		const bool was = a_entry.learned.has_value() || !a_entry.unparsedLearned.empty();
		a_entry.learned.reset();
		a_entry.unparsedLearned.clear();
		a_entry.putBack = false;
		return was;
	}

	std::vector<FormRef> LearnedMissing(std::span<const FormRef> a_learned, std::span<const FormRef> a_holds)
	{
		std::vector<FormRef> left(a_holds.begin(), a_holds.end());
		std::vector<FormRef> out;
		for (const auto& f : a_learned) {
			if (const auto it = std::ranges::find(left, f); it != left.end()) {
				left.erase(it);
			} else {
				out.push_back(f);
			}
		}
		return out;
	}

	std::vector<FormRef> LearnedTakes(DisplayKind a_kind, std::span<const FormRef> a_madeFor, std::span<const FormRef> a_learned)
	{
		if (a_kind != DisplayKind::Item && a_kind != DisplayKind::Case) {
			return { a_learned.begin(), a_learned.end() };
		}
		std::vector<FormRef> out;
		for (const auto& f : a_madeFor) {
			if (std::ranges::find(a_learned, f) != a_learned.end() && std::ranges::find(out, f) == out.end()) {
				out.push_back(f);
			}
		}
		return out;
	}

	bool SettlePutBack(DisplayBinding& a_entry, std::span<const FormRef> a_holds)
	{
		if (!a_entry.putBack || !a_entry.learned || !LearnedMissing(*a_entry.learned, a_holds).empty()) {
			return false;
		}
		a_entry.putBack = false;
		return true;
	}
}
