// PantryPal.cpp - loading/saving everything and the high-level actions used by both front ends.
#include "PantryPal.h"
#include "StringUtils.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

PantryPalApp::PantryPalApp(const std::string& dataDirectory, const std::string& stateDirectory)
    : dataDir_(dataDirectory), stateDir_(stateDirectory.empty() ? dataDirectory : stateDirectory) {}

std::string PantryPalApp::path(const std::string& fileName) const { return dataDir_ + "/" + fileName; }
std::string PantryPalApp::statePath(const std::string& fileName) const { return stateDir_ + "/" + fileName; }
std::string PantryPalApp::userPath(const std::string& fileName) const {
    return userFolder_.empty() ? statePath(fileName) : stateDir_ + "/" + userFolder_ + "/" + fileName;
}

void PantryPalApp::loadUserFiles() {
    // Start from empty objects: a missing file must not leave the previous user's data behind.
    pantry = Pantry();
    favorites = Favorites();
    shopping = ShoppingList();
    history = CookingHistory();
    settings = Settings();
    pantry.load(userPath("pantry.txt"));
    favorites.load(userPath("favorites.txt"));
    shopping.load(userPath("shopping.txt"));
    history.load(userPath("history.txt"));
    settings.load(userPath("settings.txt"));
}

void PantryPalApp::useUserFolder(const std::string& folder) {
    if (folder == userFolder_) return;
    userFolder_ = folder;
    if (!folder.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(stateDir_ + "/" + folder, ignored);
    }
    loadUserFiles();
}

std::string PantryPalApp::today() const { return todayOverride_.empty() ? todayDate() : todayOverride_; }

bool PantryPalApp::load(std::vector<std::string>& messages) {
    bool ok = true;

    if (!catalog.loadFromFile(path("ingredients.txt"))) ok = false;
    for (const std::string& e : catalog.errors()) messages.push_back("[ingredients] " + e);
    // Must happen before the recipes are read: they may use ingredients that were added on the website.
    loadIngredientChanges(messages);

    if (!recipes.loadFromFile(path("recipes.txt"), catalog, false)) {
        messages.push_back("[recipes] Cannot open " + path("recipes.txt"));
        ok = false;
    }
    recipes.loadFromFile(statePath("user_recipes.txt"), catalog, true); // optional file
    for (const std::string& e : recipes.errors()) messages.push_back("[recipes] " + e);

    // Changes made to built-in recipes on the admin page replace the shipped version.
    RecipeBook edits;
    if (edits.loadFromFile(statePath("recipe_edits.txt"), catalog, false)) {
        for (const Recipe& edited : edits.all()) {
            const Recipe* original = recipes.find(edited.id);
            if (original == nullptr || original->userCreated) continue;
            if (recipes.replace(edited, catalog).empty()) editedIds_.push_back(edited.id);
        }
        for (const std::string& e : edits.errors()) messages.push_back("[recipe edits] " + e);
    }
    // Built-in recipes deleted on the website: one id per line, '#' starts a comment.
    std::ifstream deleted(statePath("deleted_recipes.txt"));
    std::string line;
    while (std::getline(deleted, line)) {
        std::string id = trim(line);
        if (id.empty() || id[0] == '#') continue;
        const Recipe* recipe = recipes.find(id);
        if (recipe == nullptr || recipe->userCreated) continue; // already gone, or a user recipe with that id
        recipes.removeRecipe(id);
        deletedIds_.push_back(id);
    }
    // Recipes that staff hid or showed on the website: "id | hidden" or "id | shown" per line.
    std::ifstream visibility(statePath("recipe_visibility.txt"));
    while (std::getline(visibility, line)) {
        std::string text = trim(line);
        if (text.empty() || text[0] == '#') continue;
        size_t bar = text.find('|');
        if (bar == std::string::npos) continue;
        std::string id = trim(text.substr(0, bar));
        std::string value = toLower(trim(text.substr(bar + 1)));
        if (value != "hidden" && value != "shown") {
            messages.push_back("[recipe visibility] unknown value '" + value + "' for " + id);
            continue;
        }
        visibility_[id] = (value == "hidden");
    }
    for (const Recipe& r : recipes.all()) {
        if (visibility_.count(r.id)) recipes.setHidden(r.id, visibility_[r.id]);
    }
    ratings.load(statePath("ratings.txt"));
    community.load(statePath("community_votes.txt"), statePath("community_comments.txt"));

    // Translations are optional: without the files everything is shown in English.
    for (const std::string& language : {std::string("ru"), std::string("uz")}) {
        std::vector<std::string> problems;
        translations.loadFromFile(language, path("translations_" + language + ".txt"), problems);
        for (const std::string& e : problems) messages.push_back("[translations] " + e);
    }

    // Step videos are optional: without the file, recipes simply show text and photos.
    techniques.loadFromFile(path("techniques.txt"));
    for (const std::string& e : techniques.errors()) messages.push_back("[techniques] " + e);

    // User files are optional: on the very first run they do not exist yet.
    loadUserFiles();

    // Remove pantry items that are not in the catalog anymore (e.g. a hand-edited file).
    std::vector<std::string> unknown;
    for (const PantryItem& item : pantry.items()) {
        if (catalog.find(item.name) == nullptr) unknown.push_back(item.name);
    }
    for (const std::string& name : unknown) {
        pantry.remove(name);
        messages.push_back("[pantry] Removed unknown ingredient '" + name + "'");
    }
    // Remove favorites that point to recipes that no longer exist.
    std::vector<std::string> ids = favorites.ids();
    for (const std::string& id : ids) {
        if (recipes.find(id) == nullptr) favorites.remove(id);
    }
    return ok;
}

bool PantryPalApp::savePantry() const { return pantry.save(userPath("pantry.txt")); }
bool PantryPalApp::saveFavorites() const { return favorites.save(userPath("favorites.txt")); }
bool PantryPalApp::saveShopping() const { return shopping.save(userPath("shopping.txt")); }
bool PantryPalApp::saveHistory() const { return history.save(userPath("history.txt")); }
bool PantryPalApp::saveSettings() const { return settings.save(userPath("settings.txt")); }
bool PantryPalApp::saveUserRecipes() const { return recipes.saveUserRecipes(statePath("user_recipes.txt")); }
bool PantryPalApp::saveRatings() const { return ratings.save(statePath("ratings.txt")); }
bool PantryPalApp::saveCommunity() const {
    return community.save(statePath("community_votes.txt"), statePath("community_comments.txt"));
}

bool PantryPalApp::saveRecipeEdits() const {
    std::ofstream file(statePath("recipe_edits.txt"));
    if (!file.is_open()) return false;
    file << "# Built-in recipes changed on the admin page. They replace the version in recipes.txt.\n\n";
    for (const std::string& id : editedIds_) {
        const Recipe* recipe = recipes.find(id);
        if (recipe != nullptr) writeRecipe(file, *recipe);
    }
    return true;
}

bool PantryPalApp::isEdited(const std::string& id) const {
    return std::find(editedIds_.begin(), editedIds_.end(), id) != editedIds_.end();
}

std::vector<std::string> PantryPalApp::updateRecipe(const Recipe& recipe) {
    std::vector<std::string> problems = recipes.replace(recipe, catalog);
    if (!problems.empty()) return problems;
    const Recipe* saved = recipes.find(recipe.id);
    if (saved->userCreated) {
        saveUserRecipes();
    } else {
        if (!isEdited(recipe.id)) editedIds_.push_back(recipe.id);
        saveRecipeEdits();
    }
    return problems;
}

bool PantryPalApp::deleteUserRecipe(const std::string& id) {
    if (!recipes.removeUserRecipe(id)) return false;
    ratings.removeRecipe(id);
    community.removeRecipe(id);
    favorites.remove(id);
    saveUserRecipes();
    saveRatings();
    saveCommunity();
    saveFavorites();
    return true;
}

// ---------------- ingredient catalog changes ----------------

void PantryPalApp::loadIngredientChanges(std::vector<std::string>& messages) {
    shippedIngredients_.clear();
    for (const Ingredient& ingredient : catalog.all()) shippedIngredients_.push_back(ingredient.name);

    // Removed built-in ingredients: one name per line.
    std::ifstream deleted(statePath("deleted_ingredients.txt"));
    std::string line;
    while (std::getline(deleted, line)) {
        std::string name = normalizeName(line);
        if (name.empty() || trim(line)[0] == '#') continue;
        if (catalog.remove(name)) deletedIngredients_.push_back(name);
    }
    // Added or changed ingredients, in the same format as ingredients.txt (the edit wins).
    IngredientCatalog edits;
    if (edits.loadFromFile(statePath("ingredient_edits.txt"))) {
        for (const Ingredient& edited : edits.all()) {
            if (!catalog.replace(edited)) catalog.add(edited);
            ingredientEdits_[edited.name] = edited;
            deletedIngredients_.erase(std::remove(deletedIngredients_.begin(), deletedIngredients_.end(), edited.name),
                                      deletedIngredients_.end());
        }
        for (const std::string& e : edits.errors()) messages.push_back("[ingredient edits] " + e);
    }
    // Group emojis: "group | emoji" per line.
    std::ifstream groups(statePath("ingredient_groups.txt"));
    while (std::getline(groups, line)) {
        std::string text = trim(line);
        size_t bar = text.find('|');
        if (text.empty() || text[0] == '#' || bar == std::string::npos) continue;
        std::string group = normalizeName(text.substr(0, bar));
        std::string icon = trim(text.substr(bar + 1));
        if (!group.empty() && !icon.empty()) groupIcons_[group] = icon;
    }
}

bool PantryPalApp::saveIngredientChanges() const {
    std::ofstream edits(statePath("ingredient_edits.txt"));
    std::ofstream deleted(statePath("deleted_ingredients.txt"));
    std::ofstream groups(statePath("ingredient_groups.txt"));
    if (!edits.is_open() || !deleted.is_open() || !groups.is_open()) return false;
    edits << "# Ingredients added or changed on the website (same format as ingredients.txt, plus an emoji).\n";
    for (const auto& entry : ingredientEdits_) edits << ingredientLine(entry.second) << "\n";
    deleted << "# Built-in ingredients removed on the website (one name per line).\n";
    for (const std::string& name : deletedIngredients_) deleted << name << "\n";
    groups << "# Ingredient group emojis chosen on the website: group | emoji\n";
    for (const auto& entry : groupIcons_) groups << entry.first << " | " << entry.second << "\n";
    return true;
}

bool PantryPalApp::isShippedIngredient(const std::string& name) const {
    return std::find(shippedIngredients_.begin(), shippedIngredients_.end(), name) != shippedIngredients_.end();
}

bool PantryPalApp::readShippedIngredient(const std::string& name, Ingredient& out) const {
    IngredientCatalog shipped;
    if (!shipped.loadFromFile(path("ingredients.txt"))) return false;
    for (const Ingredient& ingredient : shipped.all()) {
        if (ingredient.name == name) {
            out = ingredient;
            return true;
        }
    }
    return false;
}

std::vector<std::string> PantryPalApp::recipesUsing(const std::string& name) const {
    std::vector<std::string> names;
    for (const Recipe& recipe : recipes.all()) {
        for (const RecipeIngredient& item : recipe.ingredients) {
            if (item.name == name) {
                names.push_back(recipe.name);
                break;
            }
        }
    }
    return names;
}

std::vector<std::string> PantryPalApp::saveIngredient(const Ingredient& ingredient, bool isNew) {
    std::vector<std::string> problems = validateIngredient(ingredient, catalog, isNew);
    if (!problems.empty()) return problems;
    if (isNew) catalog.add(ingredient);
    else catalog.replace(ingredient);
    ingredientEdits_[ingredient.name] = ingredient;
    deletedIngredients_.erase(std::remove(deletedIngredients_.begin(), deletedIngredients_.end(), ingredient.name),
                              deletedIngredients_.end());
    if (!saveIngredientChanges()) problems.push_back("Could not save the ingredient file.");
    return problems;
}

std::string PantryPalApp::deleteIngredient(const std::string& name) {
    if (catalog.find(name) == nullptr || catalog.find(name)->name != name) return "Ingredient not found.";
    // A recipe with an unknown ingredient would not load any more, so it must be changed first.
    std::vector<std::string> users = recipesUsing(name);
    if (!users.empty()) {
        std::string list;
        for (size_t i = 0; i < users.size() && i < 5; i++) list += (i ? ", " : "") + users[i];
        if (users.size() > 5) list += " and " + std::to_string(users.size() - 5) + " more";
        return "Used by " + std::to_string(users.size()) + " recipe(s): " + list + ". Remove it from them first.";
    }
    catalog.remove(name);
    ingredientEdits_.erase(name);
    if (isShippedIngredient(name)) deletedIngredients_.push_back(name);
    pantry.remove(name); // the current user's pantry; other pantries drop it when they are next loaded
    savePantry();
    return saveIngredientChanges() ? "" : "Could not save the ingredient file.";
}

std::string PantryPalApp::resetIngredient(const std::string& name) {
    Ingredient original;
    if (!isShippedIngredient(name) || !readShippedIngredient(name, original)) return "Only built-in ingredients can be reset.";
    bool wasDeleted = catalog.find(name) == nullptr || catalog.find(name)->name != name;
    // The shipped aliases may have been given to another ingredient in the meantime.
    std::vector<std::string> problems = validateIngredient(original, catalog, wasDeleted);
    if (!problems.empty()) return problems[0];
    if (wasDeleted) catalog.add(original);
    else catalog.replace(original);
    ingredientEdits_.erase(name);
    deletedIngredients_.erase(std::remove(deletedIngredients_.begin(), deletedIngredients_.end(), name),
                              deletedIngredients_.end());
    return saveIngredientChanges() ? "" : "Could not save the ingredient file.";
}

std::string PantryPalApp::setGroupIcon(const std::string& groupText, const std::string& iconText) {
    std::string group = normalizeName(groupText);
    std::string icon = trim(iconText);
    std::vector<std::string> groups = catalog.categories();
    if (std::find(groups.begin(), groups.end(), group) == groups.end()) return "Unknown group.";
    if (icon.size() > 16 || icon.find_first_of("|\r\n") != std::string::npos) return "Emoji must be one short emoji.";
    if (icon.empty()) groupIcons_.erase(group);
    else groupIcons_[group] = icon;
    return saveIngredientChanges() ? "" : "Could not save the ingredient file.";
}

std::string PantryPalApp::renameGroup(const std::string& fromText, const std::string& toText) {
    std::string from = normalizeName(fromText);
    std::string to = normalizeName(toText);
    std::vector<std::string> groups = catalog.categories();
    if (std::find(groups.begin(), groups.end(), from) == groups.end()) return "Unknown group.";
    if (to.empty() || to.size() > 20 || to.find_first_of("|,") != std::string::npos)
        return "New group name must be 1-20 characters, without | or ,.";
    if (to == from) return "";
    // These groups decide the vegetarian / vegan labels (IngredientCatalog::isAnimalProduct).
    for (const char* diet : {"meat", "fish", "dairy", "egg"}) {
        if (from == diet) return "The " + from + " group decides the vegetarian / vegan labels, so it cannot be renamed.";
    }
    std::vector<Ingredient> moved;
    for (const Ingredient& ingredient : catalog.all()) {
        if (ingredient.category == from) moved.push_back(ingredient);
    }
    for (Ingredient& ingredient : moved) {
        ingredient.category = to;
        catalog.replace(ingredient);
        ingredientEdits_[ingredient.name] = ingredient;
    }
    // The emoji moves along unless the target group already has one.
    if (groupIcons_.count(from)) {
        if (!groupIcons_.count(to)) groupIcons_[to] = groupIcons_[from];
        groupIcons_.erase(from);
    }
    return saveIngredientChanges() ? "" : "Could not save the ingredient file.";
}

bool PantryPalApp::saveDeletedRecipes() const {
    std::ofstream file(statePath("deleted_recipes.txt"));
    if (!file.is_open()) return false;
    file << "# Built-in recipes deleted on the website (one id per line). Remove a line to bring a recipe back.\n";
    for (const std::string& id : deletedIds_) file << id << "\n";
    return true;
}

bool PantryPalApp::deleteRecipe(const std::string& id) {
    const Recipe* recipe = recipes.find(id);
    if (recipe == nullptr) return false;
    if (recipe->userCreated) return deleteUserRecipe(id);
    recipes.removeRecipe(id);
    deletedIds_.push_back(id);
    saveDeletedRecipes();
    // An edited version must not come back either, so drop it from recipe_edits.txt.
    if (isEdited(id)) {
        editedIds_.erase(std::find(editedIds_.begin(), editedIds_.end(), id));
        saveRecipeEdits();
    }
    ratings.removeRecipe(id);
    community.removeRecipe(id);
    favorites.remove(id);
    saveRatings();
    saveCommunity();
    saveFavorites();
    return true;
}

std::string PantryPalApp::shippedRecipeName(const std::string& id) const {
    RecipeBook shipped;
    shipped.loadFromFile(path("recipes.txt"), catalog, false);
    const Recipe* recipe = shipped.find(id);
    return recipe == nullptr ? "" : recipe->name;
}

std::string PantryPalApp::restoreRecipe(const std::string& id) {
    auto it = std::find(deletedIds_.begin(), deletedIds_.end(), id);
    if (it == deletedIds_.end()) return "This recipe is not deleted.";
    if (recipes.find(id) != nullptr) return "A recipe with this id already exists.";
    // Read the shipped version again: the deleted one is no longer in memory.
    RecipeBook shipped;
    if (!shipped.loadFromFile(path("recipes.txt"), catalog, false)) return "Cannot open recipes.txt.";
    const Recipe* original = shipped.find(id);
    if (original == nullptr) return "This recipe is no longer in recipes.txt.";
    Recipe restored = *original;
    applyVisibility(restored); // a recipe hidden before it was deleted comes back hidden
    std::vector<std::string> problems = recipes.add(restored, catalog);
    if (!problems.empty()) return problems[0];
    deletedIds_.erase(it);
    saveDeletedRecipes();
    return "";
}

bool PantryPalApp::saveAll() const {
    bool ok = savePantry();
    ok = saveFavorites() && ok;
    ok = saveShopping() && ok;
    ok = saveHistory() && ok;
    ok = saveSettings() && ok;
    ok = saveUserRecipes() && ok;
    ok = saveRatings() && ok;
    ok = saveCommunity() && ok;
    return ok;
}

std::vector<MatchResult> PantryPalApp::findRecipes(const MatchQuery& query) const {
    std::vector<MatchResult> all = ::findRecipes(recipes, pantry, catalog, query, today());
    if (query.includeHidden) return all;
    std::vector<MatchResult> visible;
    for (const MatchResult& m : all) {
        if (!m.recipe->hidden) visible.push_back(m);
    }
    return visible;
}

void PantryPalApp::applyVisibility(Recipe& recipe) const {
    auto it = visibility_.find(recipe.id);
    if (it != visibility_.end()) recipe.hidden = it->second;
}

bool PantryPalApp::setRecipeHidden(const std::string& id, bool hidden) {
    if (!recipes.setHidden(id, hidden)) return false;
    visibility_[id] = hidden;
    saveRecipeVisibility();
    return true;
}

bool PantryPalApp::saveRecipeVisibility() const {
    std::ofstream file(statePath("recipe_visibility.txt"));
    if (!file.is_open()) return false;
    file << "# Recipes hidden or shown on the website: id | hidden  or  id | shown\n";
    for (const auto& entry : visibility_) file << entry.first << " | " << (entry.second ? "hidden" : "shown") << "\n";
    return true;
}

int PantryPalApp::visibleRecipeCount() const {
    int count = 0;
    for (const Recipe& r : recipes.all()) {
        if (!r.hidden) count++;
    }
    return count;
}

MatchResult PantryPalApp::evaluate(const Recipe& recipe) const {
    return evaluateRecipe(recipe, pantry, catalog, settings.assumeStaples, today());
}

int PantryPalApp::addMissingToShopping(const Recipe& recipe) {
    MatchResult match = evaluate(recipe);
    int added = 0;
    for (const std::string& name : match.missing) {
        if (shopping.add(name, recipe.name)) added++;
    }
    return added;
}

int PantryPalApp::moveCheckedToPantry() {
    std::vector<std::string> bought = shopping.checkedNames();
    int moved = 0;
    for (const std::string& name : bought) {
        const Ingredient* known = catalog.find(name);
        if (known != nullptr) {
            pantry.add(known->name, "", today());
            moved++;
        }
    }
    shopping.clearChecked();
    return moved;
}

CookedEntry PantryPalApp::markCooked(const Recipe& recipe, bool useIngredients) {
    CookedEntry entry;
    entry.date = today();
    entry.recipeId = recipe.id;

    MatchResult match = evaluate(recipe);
    for (const IngredientCheck& check : match.checks) {
        if (check.expiringSoon) entry.rescued++;
    }
    if (useIngredients) {
        // Used-up ingredients leave the pantry; staples (salt, oil...) are assumed to last.
        for (const IngredientCheck& check : match.checks) {
            const Ingredient* info = catalog.find(check.name);
            bool isStaple = info != nullptr && info->staple;
            if (!isStaple && (check.state == ItemState::Have || check.state == ItemState::OptionalHave)) {
                pantry.remove(check.name);
            }
        }
    }
    history.add(entry);
    return entry;
}

long long PantryPalApp::shoppingTotal(bool onlyUnchecked) const {
    long long total = 0;
    for (const ShoppingItem& item : shopping.items()) {
        if (onlyUnchecked && item.checked) continue;
        const Ingredient* info = catalog.find(item.name);
        if (info != nullptr) total += info->priceUzs;
    }
    return total;
}

CookingStats PantryPalApp::stats() const {
    CookingStats s;
    std::string now = today();
    std::map<std::string, int> perRecipe;
    std::map<std::string, bool> cookedOnDay;

    for (const CookedEntry& entry : history.entries()) {
        s.totalCooked++;
        s.rescuedItems += entry.rescued;
        perRecipe[entry.recipeId]++;
        cookedOnDay[entry.date] = true;
        int ago = daysBetween(entry.date, now);
        if (ago >= 0 && ago < 7) {
            s.cookedThisWeek++;
            s.last7Days[6 - ago]++;
        }
    }
    s.distinctRecipes = static_cast<int>(perRecipe.size());
    for (const auto& pair : perRecipe) {
        if (pair.second > s.favoriteRecipeCount) {
            s.favoriteRecipeCount = pair.second;
            s.favoriteRecipeId = pair.first;
        }
    }
    s.estimatedSavings = static_cast<long long>(s.totalCooked) * SAVING_PER_HOME_MEAL_UZS;

    // Streak: count back from today (or from yesterday if nothing was cooked today yet).
    std::string day = cookedOnDay.count(now) ? now : addDays(now, -1);
    while (cookedOnDay.count(day)) {
        s.streakDays++;
        day = addDays(day, -1);
    }
    return s;
}
