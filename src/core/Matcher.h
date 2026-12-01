// Matcher.h
// The Smart Matcher: compares every recipe with the pantry and finds
//   - recipes you can cook right now (0 missing ingredients), and
//   - recipes missing only one or two ingredients.
// It also applies the Student Mode filters (time, diet, budget, equipment).
#ifndef PANTRYPAL_MATCHER_H
#define PANTRYPAL_MATCHER_H

#include "Ingredient.h"
#include "Recipe.h"
#include "UserData.h"

#include <string>
#include <vector>

// Status of one recipe ingredient compared with the pantry.
enum class ItemState { Have, Staple, Missing, OptionalHave, OptionalMissing };
std::string itemStateName(ItemState state);

struct IngredientCheck {
    std::string name;
    std::string amount;
    ItemState state = ItemState::Missing;
    bool expiringSoon = false; // in the pantry and expires within 3 days
    int price = 0;             // shop price, useful when it is missing
};

struct MatchResult {
    const Recipe* recipe = nullptr;
    std::vector<IngredientCheck> checks;  // one per recipe ingredient, same order as the recipe
    std::vector<std::string> missing;     // names of missing required ingredients
    int requiredCount = 0;
    int haveCount = 0;                    // required ingredients you have (staples count as have)
    int percent = 0;                      // haveCount / requiredCount * 100
    int expiringUsed = 0;                 // how many "use soon" pantry items this recipe uses
    int missingCost = 0;                  // estimated money needed for missing items (UZS)
    std::string diet;                     // vegan / vegetarian / meat
};

struct MatchQuery {
    Settings filters;          // Student Mode filters
    std::string search;        // text search in name, tags, cuisine and ingredients
    bool browseAll = false;    // true = ignore maxMissing (show every recipe, sorted by match)
    bool includeHidden = false; // true = also hidden recipes (staff only)
};

const int EXPIRING_SOON_DAYS = 3;

// Compares one recipe with the pantry (no filtering).
MatchResult evaluateRecipe(const Recipe& recipe, const Pantry& pantry, const IngredientCatalog& catalog,
                           bool assumeStaples, const std::string& today);

// True if the recipe passes all Student Mode filters and the search text.
bool passesFilters(const MatchResult& match, const MatchQuery& query);

// Order used in the results: ready first, then fewest missing, then uses expiring food, then faster.
bool betterMatch(const MatchResult& a, const MatchResult& b);

// The main feature: all recipes that pass the filters, sorted with betterMatch.
std::vector<MatchResult> findRecipes(const RecipeBook& book, const Pantry& pantry, const IngredientCatalog& catalog,
                                     const MatchQuery& query, const std::string& today);

#endif
