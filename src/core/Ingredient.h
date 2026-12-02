// Ingredient.h
// The ingredient catalog: every ingredient PantryPal knows about, loaded from data/ingredients.txt.
// It also understands typos, plurals and other names (aliases) typed by the user.
#ifndef PANTRYPAL_INGREDIENT_H
#define PANTRYPAL_INGREDIENT_H

#include <string>
#include <vector>

struct Ingredient {
    std::string name;                  // canonical lowercase name, e.g. "green onion"
    std::string category;              // vegetable, dairy, meat, ...
    int priceUzs = 0;                  // rough price of one shop unit
    std::string buyUnit;               // what that price buys, e.g. "1 kg"
    bool staple = false;               // salt, oil, water... (most kitchens have them)
    std::vector<std::string> aliases;  // other names: plurals, Uzbek/Russian words
    std::string icon;                  // emoji; "" = show the emoji of its group (category)
};

// What happened when we tried to understand something the user typed.
enum class ResolveStatus {
    Empty,       // user typed nothing useful
    Exact,       // name or alias matched exactly
    Corrected,   // a small typo was fixed automatically ("tomatoe" -> "tomato")
    Suggestions, // several possible matches, user must choose
    Unknown      // nothing close enough
};

struct ResolveResult {
    ResolveStatus status = ResolveStatus::Unknown;
    std::string input;                    // the cleaned input
    std::string match;                    // canonical name when Exact or Corrected
    std::vector<std::string> suggestions; // possible names when Suggestions (or close guesses)
};

std::string resolveStatusName(ResolveStatus status);

class IngredientCatalog;

// Checks an ingredient typed on the admin page. 'isNew' = adding (the name must be free), otherwise
// changing the ingredient with that name. An alias may not belong to another ingredient, or typing it
// would be ambiguous. Returns the problems (empty = fine). Expects name, group and aliases normalised.
std::vector<std::string> validateIngredient(const Ingredient& ingredient, const IngredientCatalog& catalog, bool isNew);

// One line in the ingredients.txt format: name | category | price | unit | staple | aliases | icon
std::string ingredientLine(const Ingredient& ingredient);

class IngredientCatalog {
public:
    // Reads the catalog file. Returns false if the file cannot be opened.
    // Bad lines are skipped and described in errors().
    bool loadFromFile(const std::string& path);

    // Adds one ingredient (used by loadFromFile and by tests). Returns false on duplicates.
    bool add(const Ingredient& ingredient);
    // Replaces the ingredient with the same name. False if there is none.
    bool replace(const Ingredient& ingredient);
    // Removes an ingredient by its canonical name. False if there is none.
    bool remove(const std::string& name);

    // Finds by exact canonical name or alias (input is normalised first). nullptr if not found.
    const Ingredient* find(const std::string& nameOrAlias) const;

    // Understands user input with typo tolerance. See ResolveStatus.
    ResolveResult resolve(const std::string& userInput) const;

    // Ingredient names that start with or contain the text, for autocomplete. Max 'limit' results.
    std::vector<std::string> autocomplete(const std::string& text, size_t limit) const;

    const std::vector<Ingredient>& all() const { return ingredients_; }
    const std::vector<std::string>& errors() const { return errors_; }
    std::vector<std::string> categories() const; // in the order they first appear

    // Diet helpers based on category.
    static bool isAnimalMeat(const Ingredient& ingredient);   // meat or fish
    static bool isAnimalProduct(const Ingredient& ingredient); // meat, fish, dairy, egg, honey

private:
    std::vector<Ingredient> ingredients_;
    std::vector<std::string> errors_;

    // Returns the canonical name if 'word' is an exact name or alias, otherwise "".
    std::string exactLookup(const std::string& word) const;
};

#endif
