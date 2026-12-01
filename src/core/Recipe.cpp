// Recipe.cpp - reading, checking and writing recipes.
#include "Recipe.h"
#include "StringUtils.h"

#include <cctype>
#include <fstream>
#include <ostream>
#include <istream>

std::string dietOf(const Recipe& recipe, const IngredientCatalog& catalog) {
    bool hasMeat = false;
    bool hasAnimalProduct = false;
    for (const RecipeIngredient& item : recipe.ingredients) {
        if (item.optional) continue; // optional meat in a quesadilla doesn't make it a meat dish
        const Ingredient* ingredient = catalog.find(item.name);
        if (ingredient == nullptr) continue;
        if (IngredientCatalog::isAnimalMeat(*ingredient)) hasMeat = true;
        if (IngredientCatalog::isAnimalProduct(*ingredient)) hasAnimalProduct = true;
    }
    if (hasMeat) return "meat";
    if (hasAnimalProduct) return "vegetarian";
    return "vegan";
}

std::vector<std::string> validateRecipe(const Recipe& recipe, const IngredientCatalog& catalog) {
    std::vector<std::string> problems;
    if (recipe.id.empty()) problems.push_back("Recipe id is missing.");
    if (trim(recipe.name).empty()) problems.push_back("Recipe name is missing.");
    if (recipe.name.size() > 80) problems.push_back("Recipe name is too long (max 80 characters).");
    if (recipe.minutes <= 0 || recipe.minutes > 1440)
        problems.push_back("Cooking time must be between 1 and 1440 minutes.");
    if (recipe.servings <= 0 || recipe.servings > 50) problems.push_back("Servings must be between 1 and 50.");
    if (recipe.difficulty != "Easy" && recipe.difficulty != "Medium" && recipe.difficulty != "Hard")
        problems.push_back("Difficulty must be Easy, Medium or Hard.");

    int required = 0;
    for (const RecipeIngredient& item : recipe.ingredients) {
        if (catalog.find(item.name) == nullptr) problems.push_back("Unknown ingredient: '" + item.name + "'.");
        if (!item.optional) required++;
    }
    if (required == 0) problems.push_back("A recipe needs at least one required ingredient.");
    if (recipe.steps.empty()) problems.push_back("A recipe needs at least one step.");
    for (const Step& step : recipe.steps) {
        if (trim(step.text).empty()) problems.push_back("Steps cannot be empty.");
        if (step.timerSeconds < 0 || step.timerSeconds > 600 * 60) problems.push_back("Step timers must be 0-600 minutes.");
    }
    if (!recipe.videoUrl.empty() && !isYoutubeUrl(recipe.videoUrl))
        problems.push_back("Video link must be a YouTube link (https://www.youtube.com/watch?v=...).");
    for (const std::string& tool : recipe.equipment) {
        if (tool != "stove" && tool != "oven" && tool != "microwave" && tool != "kettle" && tool != "none")
            problems.push_back("Unknown equipment: '" + tool + "'.");
    }
    return problems;
}

bool parseTimer(const std::string& text, int& seconds) {
    std::string t = toLower(trim(text));
    if (t.empty()) return false;
    int a = 0, b = 0;
    size_t colon = t.find(':');
    if (colon != std::string::npos) {                       // "1:30" = minutes:seconds
        if (!parseInt(t.substr(0, colon), a) || !parseInt(t.substr(colon + 1), b)) return false;
        if (a < 0 || b < 0 || b > 59) return false;
        seconds = a * 60 + b;
        return true;
    }
    if (t.back() == 's') {                                  // "45s" = seconds
        if (!parseInt(t.substr(0, t.size() - 1), a) || a < 0) return false;
        seconds = a;
        return true;
    }
    if (!parseInt(t, a) || a < 0) return false;             // "5" = minutes (the original format)
    seconds = a * 60;
    return true;
}

std::string formatTimer(int seconds) {
    if (seconds % 60 == 0) return std::to_string(seconds / 60);
    if (seconds < 60) return std::to_string(seconds) + "s";
    int rest = seconds % 60;
    return std::to_string(seconds / 60) + ":" + (rest < 10 ? "0" : "") + std::to_string(rest);
}

bool isYoutubeUrl(const std::string& url) {
    bool longForm = startsWith(url, "https://www.youtube.com/watch?v=") && url.size() > 32;
    bool shortForm = startsWith(url, "https://youtu.be/") && url.size() > 17;
    if (!longForm && !shortForm) return false;
    // No spaces or quotes: the link is put into HTML by the browser.
    for (char c : url) {
        if (std::isspace(static_cast<unsigned char>(c)) || c == '"' || c == '<' || c == '>') return false;
    }
    return true;
}

std::string makeRecipeId(const std::string& name) {
    std::string id;
    for (char c : normalizeName(name)) {
        if (std::isalnum(static_cast<unsigned char>(c))) id += c;
        else if (!id.empty() && id.back() != '-') id += '-';
    }
    while (!id.empty() && id.back() == '-') id.pop_back();
    if (id.empty()) id = "recipe";
    return id;
}

// Splits "name | value" into two trimmed parts.
static void splitBar(const std::string& text, std::string& left, std::string& right) {
    size_t bar = text.find('|');
    if (bar == std::string::npos) {
        left = trim(text);
        right = "";
    } else {
        left = trim(text.substr(0, bar));
        right = trim(text.substr(bar + 1));
    }
}

void RecipeBook::loadFromStream(std::istream& in, const std::string& sourceName, const IngredientCatalog& catalog,
                                bool userCreated) {
    std::string line;
    int lineNumber = 0;
    bool insideRecipe = false;
    int startLine = 0;
    Recipe current;
    std::vector<std::string> currentProblems;

    while (std::getline(in, line)) {
        lineNumber++;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        if (line == "[recipe]") {
            if (insideRecipe) errors_.push_back(sourceName + " line " + std::to_string(lineNumber) +
                                                ": new [recipe] started before [end]; previous recipe skipped");
            insideRecipe = true;
            startLine = lineNumber;
            current = Recipe();
            current.userCreated = userCreated;
            currentProblems.clear();
            continue;
        }
        if (!insideRecipe) {
            errors_.push_back(sourceName + " line " + std::to_string(lineNumber) + ": text outside a [recipe] block");
            continue;
        }
        if (line == "[end]") {
            insideRecipe = false;
            std::vector<std::string> problems = currentProblems;
            for (const std::string& p : add(current, catalog)) problems.push_back(p);
            for (const std::string& p : problems) {
                errors_.push_back(sourceName + " recipe at line " + std::to_string(startLine) + " (" +
                                  (current.id.empty() ? "no id" : current.id) + "): " + p);
            }
            continue;
        }

        size_t equals = line.find('=');
        if (equals == std::string::npos) {
            currentProblems.push_back("line " + std::to_string(lineNumber) + " has no '='");
            continue;
        }
        std::string key = toLower(trim(line.substr(0, equals)));
        std::string value = trim(line.substr(equals + 1));

        if (key == "id") current.id = value;
        else if (key == "name") current.name = value;
        else if (key == "icon") current.icon = value;
        else if (key == "cuisine") current.cuisine = value;
        else if (key == "description") current.description = value;
        else if (key == "video") current.videoUrl = value;
        else if (key == "author") current.author = toLower(value);
        else if (key == "created") current.created = isValidDate(value) ? value : "";
        else if (key == "difficulty") current.difficulty = value;
        else if (key == "hidden") current.hidden = (toLower(value) == "yes" || value == "1" || toLower(value) == "true");
        else if (key == "minutes" || key == "servings") {
            int number = 0;
            if (!parseInt(value, number)) {
                currentProblems.push_back(key + " must be a whole number (line " + std::to_string(lineNumber) + ")");
            } else if (key == "minutes") current.minutes = number;
            else current.servings = number;
        } else if (key == "equipment") {
            for (const std::string& tool : split(value, ',')) current.equipment.push_back(toLower(tool));
        } else if (key == "tags") {
            for (const std::string& tag : split(value, ',')) current.tags.push_back(toLower(tag));
        } else if (key == "ingredient" || key == "optional") {
            RecipeIngredient item;
            std::string rawName;
            splitBar(value, rawName, item.amount);
            const Ingredient* known = catalog.find(rawName);
            item.name = known ? known->name : normalizeName(rawName); // aliases are accepted in files too
            item.optional = (key == "optional");
            current.ingredients.push_back(item);
        } else if (key == "step") {
            Step step;
            std::string timer;
            splitBar(value, step.text, timer);
            if (!timer.empty() && !parseTimer(timer, step.timerSeconds)) {
                currentProblems.push_back("step timer must be minutes (5), seconds (45s) or m:ss (line " + std::to_string(lineNumber) + ")");
            }
            current.steps.push_back(step);
        } else {
            currentProblems.push_back("unknown key '" + key + "' (line " + std::to_string(lineNumber) + ")");
        }
    }
    if (insideRecipe) {
        errors_.push_back(sourceName + ": recipe starting at line " + std::to_string(startLine) +
                          " has no [end]; skipped");
    }
}

bool RecipeBook::loadFromFile(const std::string& path, const IngredientCatalog& catalog, bool userCreated) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    loadFromStream(file, path, catalog, userCreated);
    return true;
}

std::vector<std::string> RecipeBook::add(const Recipe& recipe, const IngredientCatalog& catalog) {
    std::vector<std::string> problems = validateRecipe(recipe, catalog);
    if (find(recipe.id) != nullptr) problems.push_back("A recipe with id '" + recipe.id + "' already exists.");
    if (problems.empty()) recipes_.push_back(recipe);
    return problems;
}

std::vector<std::string> RecipeBook::replace(const Recipe& recipe, const IngredientCatalog& catalog) {
    std::vector<std::string> problems = validateRecipe(recipe, catalog);
    Recipe* existing = nullptr;
    for (Recipe& r : recipes_) {
        if (r.id == recipe.id) existing = &r;
    }
    if (existing == nullptr) problems.push_back("Recipe '" + recipe.id + "' does not exist.");
    if (!problems.empty()) return problems;
    Recipe updated = recipe;
    updated.userCreated = existing->userCreated;
    updated.author = existing->author;
    updated.hidden = existing->hidden; // an edit never shows or hides a recipe
    *existing = updated;
    return problems;
}

bool RecipeBook::removeUserRecipe(const std::string& id) {
    for (size_t i = 0; i < recipes_.size(); i++) {
        if (recipes_[i].id == id) {
            if (!recipes_[i].userCreated) return false;
            recipes_.erase(recipes_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

bool RecipeBook::removeRecipe(const std::string& id) {
    for (size_t i = 0; i < recipes_.size(); i++) {
        if (recipes_[i].id == id) {
            recipes_.erase(recipes_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

bool RecipeBook::setHidden(const std::string& id, bool hidden) {
    for (Recipe& r : recipes_) {
        if (r.id == id) {
            r.hidden = hidden;
            return true;
        }
    }
    return false;
}

const Recipe* RecipeBook::find(const std::string& id) const {
    for (const Recipe& recipe : recipes_) {
        if (recipe.id == id) return &recipe;
    }
    return nullptr;
}

// Values are written on one line, so we remove line breaks and the '|' separator from free text.
static std::string oneLine(const std::string& text) {
    std::string result;
    for (char c : text) {
        if (c == '\n' || c == '\r') result += ' ';
        else if (c == '|') result += '/';
        else result += c;
    }
    return trim(result);
}

void writeRecipe(std::ostream& out, const Recipe& recipe) {
    out << "[recipe]\n";
    out << "id = " << recipe.id << "\n";
    out << "name = " << oneLine(recipe.name) << "\n";
    out << "icon = " << oneLine(recipe.icon) << "\n";
    out << "cuisine = " << oneLine(recipe.cuisine) << "\n";
    out << "minutes = " << recipe.minutes << "\n";
    out << "servings = " << recipe.servings << "\n";
    out << "difficulty = " << recipe.difficulty << "\n";
    if (!recipe.author.empty()) out << "author = " << recipe.author << "\n";
    if (!recipe.created.empty()) out << "created = " << recipe.created << "\n";
    if (!recipe.equipment.empty()) out << "equipment = " << join(recipe.equipment, ", ") << "\n";
    if (!recipe.tags.empty()) out << "tags = " << oneLine(join(recipe.tags, ", ")) << "\n";
    if (!recipe.description.empty()) out << "description = " << oneLine(recipe.description) << "\n";
    if (!recipe.videoUrl.empty()) out << "video = " << oneLine(recipe.videoUrl) << "\n";
    for (const RecipeIngredient& item : recipe.ingredients) {
        out << (item.optional ? "optional = " : "ingredient = ") << item.name;
        if (!item.amount.empty()) out << " | " << oneLine(item.amount);
        out << "\n";
    }
    for (const Step& step : recipe.steps) {
        out << "step = " << oneLine(step.text);
        if (step.timerSeconds > 0) out << " | " << formatTimer(step.timerSeconds);
        out << "\n";
    }
    out << "[end]\n\n";
}

bool RecipeBook::saveUserRecipes(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# Recipes added by the user. Same format as recipes.txt.\n\n";
    for (const Recipe& recipe : recipes_) {
        if (recipe.userCreated) writeRecipe(file, recipe);
    }
    return true;
}
