// Translations.h
// Russian and Uzbek texts for the shipped data: recipe names, descriptions, steps, ingredient names and the
// words used in amounts ("2 pcs" -> "2 шт"). The English data files stay the "master copy"; the program
// logic (matching, pantry, shopping) always works with the English ingredient names, and only the text
// that is sent to the browser is translated.
//
// File format (data/translations_ru.txt, data/translations_uz.txt):
//   [ingredients]            english name = translation
//   [words]                  word inside an amount = translation   (pcs = шт)
//   [recipe tomato-omelette] name = ..., description = ..., step = ... (one per step, same order)
#ifndef PANTRYPAL_TRANSLATIONS_H
#define PANTRYPAL_TRANSLATIONS_H

#include <map>
#include <string>
#include <vector>

struct RecipeTranslation {
    std::string name;
    std::string description;
    std::vector<std::string> steps;
};

class Translations {
public:
    // Loads one language file. Returns false if it cannot be opened; problems are added to 'errors'.
    bool loadFromFile(const std::string& language, const std::string& path, std::vector<std::string>& errors);

    // "ru" or "uz" if we have that language, otherwise "en" (also for "", "EN", "de"...).
    std::string pick(const std::string& requested) const;

    // Each one gives back the English text when there is no translation, so nothing is ever empty.
    std::string ingredient(const std::string& language, const std::string& name) const;
    std::string amount(const std::string& language, const std::string& amount) const;
    std::string recipeName(const std::string& language, const std::string& recipeId, const std::string& english) const;
    std::string recipeDescription(const std::string& language, const std::string& recipeId, const std::string& english) const;
    // Steps are only translated when the translation has exactly as many steps as the recipe: if the owner
    // added or removed a step, a shifted translation would describe the wrong step, so English is shown.
    std::vector<std::string> steps(const std::string& language, const std::string& recipeId,
                                   const std::vector<std::string>& english) const;

    int recipeCount(const std::string& language) const;

private:
    struct Language {
        std::map<std::string, std::string> ingredients;
        std::map<std::string, std::string> words;
        std::map<std::string, RecipeTranslation> recipes;
    };
    std::map<std::string, Language> languages_;
    const Language* find(const std::string& language) const;
};

#endif
