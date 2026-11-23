// Translations.cpp - reads the translation files and looks texts up.
#include "Translations.h"
#include "StringUtils.h"

#include <cctype>
#include <fstream>

bool Translations::loadFromFile(const std::string& language, const std::string& path, std::vector<std::string>& errors) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    Language& lang = languages_[language];
    std::string section;   // "ingredients", "words" or "recipe"
    std::string recipeId;  // inside a [recipe ...] section
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        lineNumber++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string text = trim(line);
        if (text.empty() || text[0] == '#') continue;
        std::string where = path + " line " + std::to_string(lineNumber);
        if (text.front() == '[' && text.back() == ']') {
            std::string inside = trim(text.substr(1, text.size() - 2));
            if (inside == "ingredients" || inside == "words") {
                section = inside;
            } else if (startsWith(inside, "recipe ")) {
                section = "recipe";
                recipeId = trim(inside.substr(7));
                lang.recipes[recipeId] = RecipeTranslation();
            } else if (inside == "end") {
                section.clear();
            } else {
                errors.push_back(where + ": unknown section [" + inside + "]");
                section.clear();
            }
            continue;
        }
        size_t equals = text.find('=');
        if (equals == std::string::npos || section.empty()) {
            errors.push_back(where + ": expected 'key = text' inside a section");
            continue;
        }
        std::string key = trim(text.substr(0, equals));
        std::string value = trim(text.substr(equals + 1));
        if (value.empty()) continue;
        if (section == "ingredients") lang.ingredients[normalizeName(key)] = value;
        else if (section == "words") lang.words[toLower(key)] = value;
        else if (key == "name") lang.recipes[recipeId].name = value;
        else if (key == "description") lang.recipes[recipeId].description = value;
        else if (key == "step") lang.recipes[recipeId].steps.push_back(value);
        else errors.push_back(where + ": unknown key '" + key + "'");
    }
    return true;
}

const Translations::Language* Translations::find(const std::string& language) const {
    auto it = languages_.find(language);
    return it == languages_.end() ? nullptr : &it->second;
}

std::string Translations::pick(const std::string& requested) const {
    std::string lang = toLower(trim(requested));
    return find(lang) != nullptr ? lang : "en";
}

std::string Translations::ingredient(const std::string& language, const std::string& name) const {
    const Language* lang = find(language);
    if (lang == nullptr) return name;
    auto it = lang->ingredients.find(name);
    return it == lang->ingredients.end() ? name : it->second;
}

// Replaces whole words only: "2 tbsp" -> "2 ст. л.", but the "pc" inside "spicy" is left alone.
// Longer phrases are tried first, so "a pinch" wins over "a".
std::string Translations::amount(const std::string& language, const std::string& amount) const {
    const Language* lang = find(language);
    if (lang == nullptr || amount.empty()) return amount;
    auto isLetter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; };
    std::string lower = toLower(amount);
    std::string out;
    size_t i = 0;
    while (i < amount.size()) {
        bool replaced = false;
        if (i == 0 || !isLetter(amount[i - 1])) {
            // Take the longest word that fits here.
            size_t bestLength = 0;
            std::string best;
            for (const auto& word : lang->words) {
                const std::string& w = word.first;
                if (w.size() <= bestLength || lower.compare(i, w.size(), w) != 0) continue;
                size_t end = i + w.size();
                if (end < amount.size() && isLetter(amount[end])) continue; // only a part of a longer word
                bestLength = w.size();
                best = word.second;
            }
            if (bestLength > 0) {
                out += best;
                i += bestLength;
                replaced = true;
            }
        }
        if (!replaced) out += amount[i++];
    }
    return out;
}

std::string Translations::recipeName(const std::string& language, const std::string& recipeId, const std::string& english) const {
    const Language* lang = find(language);
    if (lang == nullptr) return english;
    auto it = lang->recipes.find(recipeId);
    return it == lang->recipes.end() || it->second.name.empty() ? english : it->second.name;
}

std::string Translations::recipeDescription(const std::string& language, const std::string& recipeId,
                                            const std::string& english) const {
    const Language* lang = find(language);
    if (lang == nullptr) return english;
    auto it = lang->recipes.find(recipeId);
    return it == lang->recipes.end() || it->second.description.empty() ? english : it->second.description;
}

std::vector<std::string> Translations::steps(const std::string& language, const std::string& recipeId,
                                             const std::vector<std::string>& english) const {
    const Language* lang = find(language);
    if (lang == nullptr) return english;
    auto it = lang->recipes.find(recipeId);
    if (it == lang->recipes.end() || it->second.steps.size() != english.size()) return english;
    return it->second.steps;
}

int Translations::recipeCount(const std::string& language) const {
    const Language* lang = find(language);
    return lang == nullptr ? 0 : static_cast<int>(lang->recipes.size());
}
