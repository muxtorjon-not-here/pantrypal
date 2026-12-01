// Recipe.h
// Recipe structures and the RecipeBook that loads them from text files.
#ifndef PANTRYPAL_RECIPE_H
#define PANTRYPAL_RECIPE_H

#include "Ingredient.h"

#include <iosfwd>
#include <string>
#include <vector>

struct RecipeIngredient {
    std::string name;       // canonical ingredient name (must exist in the catalog)
    std::string amount;     // free text: "2 pcs", "a pinch"
    bool optional = false;  // optional ingredients are never "missing"
};

struct Step {
    std::string text;
    int timerSeconds = 0;   // 0 = no timer. Seconds, so "45 seconds" in the text really is 45 s
};

struct Recipe {
    std::string id;
    std::string name;
    std::string icon = "🍽️";
    std::string cuisine = "International";
    std::string description;
    std::string difficulty = "Easy";
    int minutes = 0;
    int servings = 1;
    std::vector<std::string> equipment; // stove, oven, microwave, kettle, none
    std::vector<std::string> tags;
    std::vector<RecipeIngredient> ingredients;
    std::vector<Step> steps;
    std::string videoUrl;               // optional YouTube link showing the whole dish being cooked
    bool userCreated = false;           // true for recipes added by the user
    std::string author;                 // username of the person who added it ("" for built-in recipes)
    std::string created;                // "YYYY-MM-DD" when a user shared it (community ranking); "" for built-in
    // Hidden recipes are kept but not shown to normal users (e.g. their videos are not ready yet).
    // recipes.txt can ship a recipe hidden ("hidden = yes"); staff change it on the website.
    bool hidden = false;
};

// "vegan", "vegetarian" or "meat", worked out from the ingredient categories.
std::string dietOf(const Recipe& recipe, const IngredientCatalog& catalog);

// Checks a recipe and returns a list of problems (empty list = recipe is valid).
std::vector<std::string> validateRecipe(const Recipe& recipe, const IngredientCatalog& catalog);

// Reads a step timer as written in recipes.txt: "5" = 5 minutes, "45s" = 45 seconds,
// "1:30" = 1 minute 30 seconds. Returns false for anything else.
bool parseTimer(const std::string& text, int& seconds);

// The opposite of parseTimer: 300 -> "5", 45 -> "45s", 90 -> "1:30".
std::string formatTimer(int seconds);

// True for links we accept as a cooking video: https://www.youtube.com/watch?v=... or https://youtu.be/...
bool isYoutubeUrl(const std::string& url);

// Writes one recipe in the same text format that RecipeBook reads.
void writeRecipe(std::ostream& out, const Recipe& recipe);

// Builds an id like "my-tomato-soup" from a name.
std::string makeRecipeId(const std::string& name);

class RecipeBook {
public:
    // Loads all [recipe] blocks from a file. Invalid recipes are skipped and reported in errors().
    // Returns false only when the file cannot be opened.
    bool loadFromFile(const std::string& path, const IngredientCatalog& catalog, bool userCreated);

    // Parses recipes from any stream (used by loadFromFile and the tests).
    void loadFromStream(std::istream& in, const std::string& sourceName, const IngredientCatalog& catalog,
                        bool userCreated);

    // Adds a recipe after validating it. Problems are returned (empty = added).
    std::vector<std::string> add(const Recipe& recipe, const IngredientCatalog& catalog);

    // Removes a user-created recipe. Built-in recipes cannot be removed.
    bool removeUserRecipe(const std::string& id);
    // Removes any recipe, built-in ones too (the owner deleting a shipped recipe). False if not found.
    bool removeRecipe(const std::string& id);
    // Hides or shows a recipe for normal users. False if not found.
    bool setHidden(const std::string& id, bool hidden);

    // Replaces the recipe with the same id (an edit). The "user created" flag and author stay as they were.
    // Returns the problems (empty = replaced).
    std::vector<std::string> replace(const Recipe& recipe, const IngredientCatalog& catalog);

    // Saves only the user-created recipes to a file.
    bool saveUserRecipes(const std::string& path) const;

    const Recipe* find(const std::string& id) const;
    const std::vector<Recipe>& all() const { return recipes_; }
    const std::vector<std::string>& errors() const { return errors_; }

private:
    std::vector<Recipe> recipes_;
    std::vector<std::string> errors_;
};

#endif
