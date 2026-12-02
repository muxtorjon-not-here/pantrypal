// PantryPal.h
// The application "core": owns all data and offers the high-level actions.
// Both front ends (console menu and web server) use this same class, so the
// program logic is written once, in C++.
#ifndef PANTRYPAL_APP_H
#define PANTRYPAL_APP_H

#include "Community.h"
#include "Ingredient.h"
#include "Matcher.h"
#include "Recipe.h"
#include "Techniques.h"
#include "Translations.h"
#include "UserData.h"

#include <map>
#include <string>
#include <vector>

struct CookingStats {
    int totalCooked = 0;
    int cookedThisWeek = 0;
    int distinctRecipes = 0;
    int rescuedItems = 0;          // expiring items used before they went bad
    long long estimatedSavings = 0; // UZS saved compared with ordering delivery
    int streakDays = 0;            // days in a row (ending today or yesterday) with a cooked meal
    std::string favoriteRecipeId;  // most cooked recipe
    int favoriteRecipeCount = 0;
    int last7Days[7] = {0, 0, 0, 0, 0, 0, 0}; // index 6 = today
};

// Average delivery meal minus average home-cooked portion, used for the savings estimate.
const int SAVING_PER_HOME_MEAL_UZS = 35000;

class PantryPalApp {
public:
    // 'dataDirectory' holds the shipped files (ingredients, recipes, techniques).
    // 'stateDirectory' holds everything that changes while the program runs (user files, accounts, uploads).
    // The console app uses the same folder for both; the web server can keep them apart ("" = same folder).
    explicit PantryPalApp(const std::string& dataDirectory, const std::string& stateDirectory = "");

    // Loads catalog, recipes and all user files. Problems are added to 'messages'.
    // Returns false only if the essential files (ingredients/recipes) are missing.
    bool load(std::vector<std::string>& messages);

    // ---- saving (each one writes a single small file) ----
    bool savePantry() const;
    bool saveFavorites() const;
    bool saveShopping() const;
    bool saveHistory() const;
    bool saveSettings() const;
    bool saveUserRecipes() const;
    bool saveRecipeEdits() const;  // built-in recipes changed by the owner / moderators
    bool saveRatings() const;
    bool saveCommunity() const;  // likes and comments
    bool saveAll() const;

    // ---- several users (web server) ----
    // Switches pantry, favorites, shopping list, history and settings to the files in
    // <state>/<folder>/ (e.g. "users/ali"). "" = the state folder itself (the console app).
    // Every change is saved straight away, so switching only has to load the other user's files.
    void useUserFolder(const std::string& folder);
    const std::string& userFolder() const { return userFolder_; }

    // Changes a recipe (text, steps, timers, video link). Built-in recipes are saved to recipe_edits.txt,
    // so recipes.txt stays as shipped. Returns the problems (empty = saved).
    std::vector<std::string> updateRecipe(const Recipe& recipe);
    // Deletes a recipe that a user added, and its ratings. False for built-in recipes.
    bool deleteUserRecipe(const std::string& id);
    // Deletes any recipe. A built-in one is only hidden: its id goes to deleted_recipes.txt,
    // so recipes.txt stays as shipped and the recipe stays gone after a restart. False if not found.
    bool deleteRecipe(const std::string& id);
    bool saveDeletedRecipes() const;
    // Brings a deleted built-in recipe back from recipes.txt (as shipped: edits, ratings and comments
    // were removed when it was deleted). Returns "" on success, otherwise the problem.
    std::string restoreRecipe(const std::string& id);
    const std::vector<std::string>& deletedRecipeIds() const { return deletedIds_; }
    // Name of a deleted built-in recipe, read from recipes.txt ("" if unknown).
    std::string shippedRecipeName(const std::string& id) const;
    // Hides a recipe from normal users or shows it again. Saved in recipe_visibility.txt, which
    // wins over "hidden = yes" in recipes.txt. False if the recipe does not exist.
    bool setRecipeHidden(const std::string& id, bool hidden);
    bool saveRecipeVisibility() const;
    int visibleRecipeCount() const;

    // ---- ingredient catalog (admin page) ----
    // ingredients.txt is never changed: added and changed ingredients go to ingredient_edits.txt, removed
    // built-in ones to deleted_ingredients.txt and group emojis to ingredient_groups.txt (state folder).
    // Adds (isNew) or changes an ingredient. Returns the problems (empty = saved).
    std::vector<std::string> saveIngredient(const Ingredient& ingredient, bool isNew);
    // Removes an ingredient. Not allowed while a recipe uses it. Returns "" or the problem.
    std::string deleteIngredient(const std::string& name);
    // Puts a built-in ingredient back as shipped (undoes a change or a removal). Returns "" or the problem.
    std::string resetIngredient(const std::string& name);
    // Recipes (names) that use an ingredient, also as an optional one.
    std::vector<std::string> recipesUsing(const std::string& name) const;
    bool isShippedIngredient(const std::string& name) const;
    bool isIngredientEdited(const std::string& name) const { return ingredientEdits_.count(name) > 0; }
    const std::vector<std::string>& deletedIngredients() const { return deletedIngredients_; }
    // Emoji of a group ("" = the website's default emoji for it). "" as icon removes the choice.
    std::string setGroupIcon(const std::string& group, const std::string& icon);
    // Moves every ingredient of a group to another (new or existing) group. Returns "" or the problem.
    std::string renameGroup(const std::string& from, const std::string& to);
    const std::map<std::string, std::string>& groupIcons() const { return groupIcons_; }
    bool isEdited(const std::string& id) const;

    // ---- high-level actions ----
    std::vector<MatchResult> findRecipes(const MatchQuery& query) const;
    MatchResult evaluate(const Recipe& recipe) const;
    int addMissingToShopping(const Recipe& recipe);   // returns number of items added
    int moveCheckedToPantry();                        // bought items go into the pantry
    CookedEntry markCooked(const Recipe& recipe, bool useIngredients);
    long long shoppingTotal(bool onlyUnchecked) const;
    CookingStats stats() const;

    std::string today() const;
    void setTodayForTesting(const std::string& date) { todayOverride_ = date; }
    const std::string& dataDirectory() const { return dataDir_; }
    const std::string& stateDirectory() const { return stateDir_; }

    // All data is public so the front ends can read it easily.
    IngredientCatalog catalog;
    RecipeBook recipes;
    TechniqueLibrary techniques; // which cooking video to show for each step
    Pantry pantry;
    Favorites favorites;
    ShoppingList shopping;
    CookingHistory history;
    Settings settings;
    RatingBook ratings;          // shared by all users
    CommunityBook community;     // likes / dislikes and comments, shared by all users
    Translations translations;   // Russian and Uzbek recipe texts (data/translations_ru.txt, _uz.txt)

private:
    std::string dataDir_;
    std::string stateDir_;
    std::string userFolder_;
    std::string todayOverride_;
    std::vector<std::string> editedIds_; // built-in recipes that have been changed
    std::vector<std::string> deletedIds_; // built-in recipes that the owner / moderators deleted
    std::map<std::string, bool> visibility_; // recipe id -> hidden, as chosen by staff on the website
    std::map<std::string, Ingredient> ingredientEdits_;  // added or changed on the website, by name
    std::vector<std::string> deletedIngredients_;          // built-in ingredients removed on the website
    std::vector<std::string> shippedIngredients_;          // names in ingredients.txt
    std::map<std::string, std::string> groupIcons_;        // group -> emoji chosen on the website
    void loadIngredientChanges(std::vector<std::string>& messages);
    bool saveIngredientChanges() const;
    bool readShippedIngredient(const std::string& name, Ingredient& out) const;
    void applyVisibility(Recipe& recipe) const;
    std::string path(const std::string& fileName) const;      // shipped file
    std::string statePath(const std::string& fileName) const; // shared changing file
    std::string userPath(const std::string& fileName) const;  // file of the current user
    void loadUserFiles();
};

#endif
