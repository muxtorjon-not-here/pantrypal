// Ingredient.cpp - loading the catalog and understanding what the user typed.
#include "Ingredient.h"
#include "StringUtils.h"

#include <algorithm>
#include <fstream>

std::string resolveStatusName(ResolveStatus status) {
    switch (status) {
        case ResolveStatus::Empty: return "empty";
        case ResolveStatus::Exact: return "exact";
        case ResolveStatus::Corrected: return "corrected";
        case ResolveStatus::Suggestions: return "suggestions";
        case ResolveStatus::Unknown: return "unknown";
    }
    return "unknown";
}

bool IngredientCatalog::loadFromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        errors_.push_back("Cannot open " + path);
        return false;
    }

    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        lineNumber++;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        // Split by '|' but keep empty fields so positions stay correct.
        std::vector<std::string> fields;
        size_t start = 0;
        while (true) {
            size_t bar = line.find('|', start);
            fields.push_back(trim(line.substr(start, bar - start)));
            if (bar == std::string::npos) break;
            start = bar + 1;
        }

        std::string where = path + " line " + std::to_string(lineNumber) + ": ";
        if (fields.size() < 5) {
            errors_.push_back(where + "expected at least 5 fields separated by |");
            continue;
        }

        Ingredient ingredient;
        ingredient.name = normalizeName(fields[0]);
        ingredient.category = normalizeName(fields[1]);
        ingredient.buyUnit = fields[3];
        ingredient.staple = (fields[4] == "1");
        if (ingredient.name.empty() || ingredient.category.empty()) {
            errors_.push_back(where + "name and category are required");
            continue;
        }
        if (!parseInt(fields[2], ingredient.priceUzs) || ingredient.priceUzs < 0) {
            errors_.push_back(where + "price must be a whole number >= 0");
            continue;
        }
        if (fields.size() > 5) {
            for (const std::string& alias : split(fields[5], ',')) {
                std::string clean = normalizeName(alias);
                if (!clean.empty()) ingredient.aliases.push_back(clean);
            }
        }
        if (fields.size() > 6) ingredient.icon = fields[6]; // optional emoji (set on the admin page)
        if (!add(ingredient)) {
            errors_.push_back(where + "duplicate ingredient '" + ingredient.name + "'");
        }
    }
    return true;
}

bool IngredientCatalog::add(const Ingredient& ingredient) {
    for (const Ingredient& existing : ingredients_) {
        if (existing.name == ingredient.name) return false;
    }
    ingredients_.push_back(ingredient);
    return true;
}

bool IngredientCatalog::replace(const Ingredient& ingredient) {
    for (Ingredient& existing : ingredients_) {
        if (existing.name == ingredient.name) {
            existing = ingredient;
            return true;
        }
    }
    return false;
}

bool IngredientCatalog::remove(const std::string& name) {
    for (size_t i = 0; i < ingredients_.size(); i++) {
        if (ingredients_[i].name == name) {
            ingredients_.erase(ingredients_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

// A field may not contain the characters the file format uses as separators.
static bool hasSeparator(const std::string& text) {
    return text.find_first_of("|,\r\n") != std::string::npos;
}

std::vector<std::string> validateIngredient(const Ingredient& ing, const IngredientCatalog& catalog, bool isNew) {
    std::vector<std::string> problems;
    if (ing.name.empty()) problems.push_back("Name is required.");
    else if (ing.name.size() > 40) problems.push_back("Name must be at most 40 characters.");
    else if (hasSeparator(ing.name) || ing.name[0] == '#') problems.push_back("Name may not contain | or , or start with #.");
    if (ing.category.empty()) problems.push_back("Group is required.");
    else if (ing.category.size() > 20 || hasSeparator(ing.category))
        problems.push_back("Group must be at most 20 characters, without | or ,.");
    if (ing.priceUzs < 0 || ing.priceUzs > 10000000) problems.push_back("Price must be between 0 and 10000000 so'm.");
    if (ing.buyUnit.empty()) problems.push_back("Unit is required (what the price buys, e.g. 1 kg).");
    else if (ing.buyUnit.size() > 20 || hasSeparator(ing.buyUnit))
        problems.push_back("Unit must be at most 20 characters, without | or ,.");
    if (ing.icon.size() > 16 || hasSeparator(ing.icon)) problems.push_back("Emoji must be one short emoji.");
    if (ing.aliases.size() > 30) problems.push_back("At most 30 other names.");

    const Ingredient* existing = nullptr;
    for (const Ingredient& other : catalog.all()) {
        if (other.name == ing.name) existing = &other;
    }
    if (isNew && existing != nullptr) problems.push_back("An ingredient called '" + ing.name + "' already exists.");
    if (!isNew && existing == nullptr) problems.push_back("Ingredient '" + ing.name + "' not found.");
    if (isNew && existing == nullptr && !ing.name.empty()) {
        // The new name must not already be another ingredient's alias either.
        const Ingredient* owner = catalog.find(ing.name);
        if (owner != nullptr) problems.push_back("'" + ing.name + "' is already another name of " + owner->name + ".");
    }
    for (const std::string& alias : ing.aliases) {
        if (alias.size() > 40 || hasSeparator(alias)) {
            problems.push_back("Other name '" + alias + "' is too long or contains | or ,.");
            continue;
        }
        const Ingredient* owner = catalog.find(alias);
        if (owner != nullptr && owner->name != ing.name) problems.push_back("'" + alias + "' already means " + owner->name + ".");
    }
    return problems;
}

std::string ingredientLine(const Ingredient& ing) {
    std::string aliases;
    for (const std::string& alias : ing.aliases) aliases += (aliases.empty() ? "" : ", ") + alias;
    return ing.name + " | " + ing.category + " | " + std::to_string(ing.priceUzs) + " | " + ing.buyUnit + " | " +
           (ing.staple ? "1" : "0") + " | " + aliases + " | " + ing.icon;
}

std::string IngredientCatalog::exactLookup(const std::string& word) const {
    for (const Ingredient& ingredient : ingredients_) {
        if (ingredient.name == word) return ingredient.name;
    }
    for (const Ingredient& ingredient : ingredients_) {
        for (const std::string& alias : ingredient.aliases) {
            if (alias == word) return ingredient.name;
        }
    }
    return "";
}

const Ingredient* IngredientCatalog::find(const std::string& nameOrAlias) const {
    std::string name = exactLookup(normalizeName(nameOrAlias));
    if (name.empty()) return nullptr;
    for (const Ingredient& ingredient : ingredients_) {
        if (ingredient.name == name) return &ingredient;
    }
    return nullptr;
}

// How many typos we forgive depends on word length: short words must be almost exact.
static int allowedTypos(const std::string& word) {
    if (word.size() <= 3) return 0;
    if (word.size() <= 5) return 1;
    if (word.size() <= 9) return 2;
    return 3;
}

ResolveResult IngredientCatalog::resolve(const std::string& userInput) const {
    ResolveResult result;
    result.input = normalizeName(userInput);
    if (result.input.empty()) {
        result.status = ResolveStatus::Empty;
        return result;
    }

    // 1) exact name or alias
    std::string exact = exactLookup(result.input);
    // 2) plural form ("tomatoes" -> "tomato"), applied to the last word only ("green onions")
    if (exact.empty()) {
        size_t lastSpace = result.input.find_last_of(' ');
        std::string head = (lastSpace == std::string::npos) ? "" : result.input.substr(0, lastSpace + 1);
        std::string last = (lastSpace == std::string::npos) ? result.input : result.input.substr(lastSpace + 1);
        exact = exactLookup(head + singularize(last));
    }
    if (!exact.empty()) {
        result.status = ResolveStatus::Exact;
        result.match = exact;
        return result;
    }

    // 3) typo tolerance: compare against every name and alias and keep the best distance per ingredient
    struct Candidate {
        std::string name;
        int distance;
    };
    std::vector<Candidate> candidates;
    int limit = allowedTypos(result.input);

    for (const Ingredient& ingredient : ingredients_) {
        int best = levenshtein(result.input, ingredient.name);
        for (const std::string& alias : ingredient.aliases) {
            best = std::min(best, levenshtein(result.input, alias));
        }
        bool prefixMatch = result.input.size() >= 2 && startsWith(ingredient.name, result.input);
        if (best <= limit + 1 || prefixMatch) {
            candidates.push_back({ingredient.name, prefixMatch ? std::min(best, limit + 1) : best});
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        return a.name < b.name;
    });

    if (candidates.empty()) {
        result.status = ResolveStatus::Unknown;
        return result;
    }

    // One clear winner within the allowed typos -> correct automatically.
    bool clearWinner = candidates[0].distance <= limit &&
                       (candidates.size() == 1 || candidates[1].distance > candidates[0].distance);
    if (clearWinner) {
        result.status = ResolveStatus::Corrected;
        result.match = candidates[0].name;
        return result;
    }

    result.status = ResolveStatus::Suggestions;
    for (size_t i = 0; i < candidates.size() && i < 5; i++) {
        result.suggestions.push_back(candidates[i].name);
    }
    return result;
}

std::vector<std::string> IngredientCatalog::autocomplete(const std::string& text, size_t limit) const {
    std::string query = normalizeName(text);
    std::vector<std::string> startsList, containsList;
    if (query.empty()) return startsList;

    for (const Ingredient& ingredient : ingredients_) {
        bool starts = startsWith(ingredient.name, query);
        bool contains = ingredient.name.find(query) != std::string::npos;
        for (const std::string& alias : ingredient.aliases) {
            if (startsWith(alias, query)) starts = true;
        }
        if (starts) startsList.push_back(ingredient.name);
        else if (contains) containsList.push_back(ingredient.name);
    }
    for (const std::string& name : containsList) startsList.push_back(name);
    if (startsList.size() > limit) startsList.resize(limit);
    return startsList;
}

std::vector<std::string> IngredientCatalog::categories() const {
    std::vector<std::string> result;
    for (const Ingredient& ingredient : ingredients_) {
        if (std::find(result.begin(), result.end(), ingredient.category) == result.end()) {
            result.push_back(ingredient.category);
        }
    }
    return result;
}

bool IngredientCatalog::isAnimalMeat(const Ingredient& ingredient) {
    return ingredient.category == "meat" || ingredient.category == "fish";
}

bool IngredientCatalog::isAnimalProduct(const Ingredient& ingredient) {
    return isAnimalMeat(ingredient) || ingredient.category == "dairy" || ingredient.category == "egg" ||
           ingredient.name == "honey";
}
