// Techniques.h
// Chooses the animated pictures (SVG) shown for each recipe step.
// The library is loaded from data/techniques.txt. For a step such as
// "Peel the potatoes and cut them into thin sticks" it returns {peel, cut-potato}.
#ifndef PANTRYPAL_TECHNIQUES_H
#define PANTRYPAL_TECHNIQUES_H

#include <string>
#include <vector>

struct Technique {
    std::string id;                    // "cut-potato"
    std::string animationFile;         // "cut-potato.svg" (inside web/media/steps)
    std::string title;                 // "Cutting potatoes"
    std::vector<std::string> actions;  // words such as "cut", "slice"
    std::vector<std::string> objects;  // words such as "potato" (empty = any)
    std::string equipment = "any";     // what the clip shows: stove, microwave, kettle or any
};

// True if 'word' appears in 'text' as a whole word, allowing common English endings
// (s, es, ed, d, ing, ped, ping, ...). Returns the position or std::string::npos.
size_t findWord(const std::string& lowerText, const std::string& word, size_t from = 0);

class TechniqueLibrary {
public:
    // Returns false if the file cannot be opened. Bad lines are reported in errors().
    bool loadFromFile(const std::string& path);
    void add(const Technique& technique) { techniques_.push_back(technique); }

    // The techniques that match a step, in the order the actions appear in the text (at most maxClips).
    // 'recipeEquipment' (e.g. {"microwave"}) removes clips showing equipment the recipe does not use,
    // so a microwave recipe never shows a frying pan. An empty list means "no filtering".
    std::vector<const Technique*> forStep(const std::string& stepText,
                                          const std::vector<std::string>& recipeEquipment = {},
                                          size_t maxClips = 2) const;

    const std::vector<Technique>& all() const { return techniques_; }
    const std::vector<std::string>& errors() const { return errors_; }

private:
    std::vector<Technique> techniques_;
    std::vector<std::string> errors_;
};

#endif
