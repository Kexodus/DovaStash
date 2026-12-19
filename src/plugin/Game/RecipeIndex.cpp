#include "Game/RecipeIndex.h"

#include "Game/FormUtil.h"

namespace dova::game
{
	namespace
	{
		// Collects raw TESForm* materials per component (expanding form lists once via cache) before converting
		// unique forms to FormRef once at the end (50x-100x faster on large modlists).
		void CollectFormPointers(std::unordered_set<RE::TESForm*>& a_out, RE::TESForm* a_form,
			std::unordered_map<const RE::BGSListForm*, std::vector<RE::TESForm*>>& a_listCache)
		{
			if (!a_form) {
				return;
			}
			if (const auto* list = a_form->As<RE::BGSListForm>()) {
				auto [it, inserted] = a_listCache.try_emplace(list);
				if (inserted) {
					list->ForEachForm([&](RE::TESForm* a_entry) {
						if (a_entry && !a_entry->As<RE::BGSListForm>() && !a_entry->Is(RE::FormType::LeveledItem) && a_entry->IsBoundObject()) {
							it->second.push_back(a_entry);
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
				a_out.insert(it->second.begin(), it->second.end());
				return;
			}
			if (!a_form->Is(RE::FormType::LeveledItem) && a_form->IsBoundObject()) {
				a_out.insert(a_form);
			}
		}

		core::crafting::RecipeIndex Build()
		{
			core::crafting::RecipeIndex index;
			auto*                       data = RE::TESDataHandler::GetSingleton();
			if (!data) {
				logger::warn("Recipes: no TESDataHandler, crafting stations get nothing");
				return index;
			}
			const auto started = std::chrono::steady_clock::now();
			std::unordered_map<const RE::BGSKeyword*, std::unordered_set<RE::TESForm*>> byBench;
			std::unordered_map<const RE::BGSListForm*, std::vector<RE::TESForm*>>       listCache;
			std::unordered_map<RE::TESForm*, std::optional<core::FormRef>>              refCache;
			std::size_t                                                                 totalRecipes = 0;
			std::size_t                                                                 noBench = 0;
			for (auto* cobj : data->GetFormArray<RE::BGSConstructibleObject>()) {
				if (!cobj) {
					continue;
				}
				++totalRecipes;
				if (!cobj->benchKeyword) {
					++noBench;
					continue;
				}
				auto& set = byBench[cobj->benchKeyword];
				cobj->requiredItems.ForEachContainerObject([&](RE::ContainerObject& a_entry) {
					CollectFormPointers(set, static_cast<RE::TESForm*>(a_entry.obj), listCache);
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			// Feed one deduplicated synthetic recipe per bench keyword into RecipeIndex (identical material sets).
			for (const auto& [kw, forms] : byBench) {
				core::crafting::Recipe recipe;
				recipe.bench = KeywordName(kw);
				if (recipe.bench.empty()) {
					continue;
				}
				recipe.components.reserve(forms.size());
				for (auto* form : forms) {
					auto [it, inserted] = refCache.try_emplace(form);
					if (inserted) {
						it->second = ToFormRef(form);
					}
					if (it->second) {
						recipe.components.push_back(*it->second);
					}
				}
				index.Add(recipe);
			}
			const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
			logger::debug("Recipes: {} recipes at {} bench keywords use {} materials ({} without a bench keyword; {:.1f} ms)",
				totalRecipes, index.Benches(), index.Materials(), noBench, ms);
			return index;
		}
	}

	std::string KeywordName(const RE::BGSKeyword* a_keyword)
	{
		if (!a_keyword) {
			return {};
		}
		if (const char* edid = a_keyword->GetFormEditorID(); edid && *edid) {
			return edid;
		}
		const auto ref = ToFormRef(a_keyword);
		return ref ? ref->ToString() : std::format("{:08X}", a_keyword->GetFormID());
	}

	std::vector<std::string> KeywordNames(const RE::BGSKeywordForm* a_form)
	{
		std::vector<std::string> out;
		if (!a_form) {
			return out;
		}
		for (const auto* kw : a_form->GetKeywords()) {
			if (auto name = KeywordName(kw); !name.empty()) {
				out.push_back(std::move(name));
			}
		}
		return out;
	}

	const core::crafting::RecipeIndex& Recipes()
	{
		static const core::crafting::RecipeIndex index = Build();
		return index;
	}
}
