// Matcher.cpp - the Smart Matcher (see the "Find recipes" flowchart in the project slides).
//
//   load pantry -> for each recipe count missing ingredients -> missing <= 2 ? keep : skip
//   -> sort: ready first, then fewest missing -> show list
#include "Matcher.h"
#include "StringUtils.h"

#include <algorithm>

std::string itemStateName(ItemState state) {
    switch (state) {
        case ItemState::Have: return "have";
        case ItemState::Staple: return "staple";
        case ItemState::Missing: return "missing";
        case ItemState::OptionalHave: return "optional-have";
        case ItemState::OptionalMissing: return "optional-missing";
    }
    return "missing";
}

MatchResult evaluateRecipe(const Recipe& recipe, const Pantry& pantry, const IngredientCatalog& catalog,
                           bool assumeStaples, const std::string& today) {
    MatchResult result;
    result.recipe = &recipe;
    result.diet = dietOf(recipe, catalog);

    for (const RecipeIngredient& item : recipe.ingredients) {
        IngredientCheck check;
        check.name = item.name;
        check.amount = item.amount;

        const Ingredient* info = catalog.find(item.name);
        bool isStaple = info != nullptr && info->staple;
        if (info != nullptr) check.price = info->priceUzs;

        const PantryItem* owned = pantry.get(item.name);
        bool have = owned != nullptr;
        if (owned != nullptr && !owned->expiry.empty() && daysBetween(today, owned->expiry) <= EXPIRING_SOON_DAYS) {
            check.expiringSoon = true;
            result.expiringUsed++;
        }

        if (item.optional) {
            check.state = have ? ItemState::OptionalHave : ItemState::OptionalMissing;
        } else {
            result.requiredCount++;
            if (have) {
                check.state = ItemState::Have;
                result.haveCount++;
            } else if (isStaple && assumeStaples) {
                check.state = ItemState::Staple;
                result.haveCount++;
            } else {
                check.state = ItemState::Missing;
                result.missing.push_back(item.name);
                result.missingCost += check.price;
            }
        }
        result.checks.push_back(check);
    }

    result.percent = result.requiredCount == 0 ? 0 : (result.haveCount * 100) / result.requiredCount;
    return result;
}

static bool matchesSearch(const Recipe& recipe, const std::string& search) {
    std::string text = trim(search);
    if (text.empty()) return true;
    if (containsText(recipe.name, text) || containsText(recipe.cuisine, text)) return true;
    for (const std::string& tag : recipe.tags) {
        if (containsText(tag, text)) return true;
    }
    for (const RecipeIngredient& item : recipe.ingredients) {
        if (containsText(item.name, text)) return true;
    }
    return false;
}

bool passesFilters(const MatchResult& match, const MatchQuery& query) {
    const Recipe& recipe = *match.recipe;
    const Settings& f = query.filters;

    if (!query.browseAll && static_cast<int>(match.missing.size()) > f.maxMissing) return false;
    if (f.maxMinutes > 0 && recipe.minutes > f.maxMinutes) return false;
    if (f.diet == "vegetarian" && match.diet == "meat") return false;
    if (f.diet == "vegan" && match.diet != "vegan") return false;
    if (f.maxBudget > 0 && match.missingCost > f.maxBudget) return false;
    for (const std::string& tool : recipe.equipment) {
        if (!f.hasEquipment(tool)) return false;
    }
    return matchesSearch(recipe, query.search);
}

bool betterMatch(const MatchResult& a, const MatchResult& b) {
    if (a.missing.size() != b.missing.size()) return a.missing.size() < b.missing.size();
    if (a.expiringUsed != b.expiringUsed) return a.expiringUsed > b.expiringUsed;
    if (a.percent != b.percent) return a.percent > b.percent;
    if (a.recipe->minutes != b.recipe->minutes) return a.recipe->minutes < b.recipe->minutes;
    return a.recipe->name < b.recipe->name;
}

std::vector<MatchResult> findRecipes(const RecipeBook& book, const Pantry& pantry, const IngredientCatalog& catalog,
                                     const MatchQuery& query, const std::string& today) {
    std::vector<MatchResult> results;
    for (const Recipe& recipe : book.all()) {
        MatchResult match = evaluateRecipe(recipe, pantry, catalog, query.filters.assumeStaples, today);
        if (passesFilters(match, query)) results.push_back(match);
    }
    std::sort(results.begin(), results.end(), betterMatch);
    return results;
}
