// Techniques.cpp - reads data/techniques.txt and picks step animations for recipe steps.
#include "Techniques.h"
#include "StringUtils.h"

#include <algorithm>
#include <cctype>
#include <fstream>

static bool isLetter(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

size_t findWord(const std::string& lowerText, const std::string& word, size_t from) {
    // Endings we accept after a word: slice -> slices/sliced, chop -> chopped/chopping, egg -> eggs ...
    static const char* endings[] = {"", "s", "es", "ed", "d", "ing", "ped", "ping", "ted", "ting",
                                    "ned", "ning", "ged", "ging", "ies", "ied"};
    if (word.empty()) return std::string::npos;
    size_t pos = lowerText.find(word, from);
    while (pos != std::string::npos) {
        bool leftOk = pos == 0 || !isLetter(lowerText[pos - 1]);
        if (leftOk) {
            size_t after = pos + word.size();
            for (const char* ending : endings) {
                std::string e = ending;
                size_t end = after + e.size();
                if (lowerText.compare(after, e.size(), e) == 0 && (end >= lowerText.size() || !isLetter(lowerText[end]))) {
                    return pos;
                }
            }
        }
        pos = lowerText.find(word, pos + 1);
    }
    return std::string::npos;
}

bool TechniqueLibrary::loadFromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        lineNumber++;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        std::vector<std::string> fields;
        size_t start = 0;
        while (true) {
            size_t bar = line.find('|', start);
            fields.push_back(trim(line.substr(start, bar - start)));
            if (bar == std::string::npos) break;
            start = bar + 1;
        }
        if (fields.size() < 4 || fields[0].empty() || fields[1].empty()) {
            errors_.push_back(path + " line " + std::to_string(lineNumber) + ": expected id | file | title | actions | objects");
            continue;
        }
        Technique t;
        t.id = fields[0];
        t.animationFile = fields[1];
        t.title = fields[2];
        for (const std::string& a : split(toLower(fields[3]), ',')) t.actions.push_back(a);
        if (fields.size() > 4) {
            for (const std::string& o : split(toLower(fields[4]), ',')) t.objects.push_back(o);
        }
        if (fields.size() > 5 && !fields[5].empty()) t.equipment = toLower(fields[5]);
        if (t.equipment != "any" && t.equipment != "stove" && t.equipment != "oven" && t.equipment != "microwave" &&
            t.equipment != "kettle") {
            errors_.push_back(path + " line " + std::to_string(lineNumber) + ": unknown equipment '" + t.equipment + "'");
            continue;
        }
        if (t.actions.empty()) {
            errors_.push_back(path + " line " + std::to_string(lineNumber) + ": technique needs at least one action word");
            continue;
        }
        techniques_.push_back(t);
    }
    return true;
}

namespace {
// One possible match: technique 'index' because of an action word at 'position'.
struct Hit {
    size_t position;  // where the action word is in the step text
    size_t distance;  // how far the object word is from the action word (smaller = better)
    size_t index;     // technique order in the file (earlier = preferred on ties)
};
}  // namespace

std::vector<const Technique*> TechniqueLibrary::forStep(const std::string& stepText,
                                                        const std::vector<std::string>& recipeEquipment,
                                                        size_t maxClips) const {
    const size_t GENERIC = 100000;    // techniques without objects lose against specific ones
    const size_t MAX_DISTANCE = 60;   // the object must be close to the action word (about 10 words)
    std::string text = toLower(stepText);
    std::vector<Hit> hits;

    for (size_t i = 0; i < techniques_.size(); i++) {
        const Technique& t = techniques_[i];
        // Never show equipment the recipe does not use (no frying pan in a microwave recipe).
        if (!recipeEquipment.empty() && t.equipment != "any" &&
            std::find(recipeEquipment.begin(), recipeEquipment.end(), t.equipment) == recipeEquipment.end()) {
            continue;
        }
        for (const std::string& action : t.actions) {
            // look at every place where this action word appears
            size_t from = 0;
            while (from < text.size()) {
                size_t p = findWord(text, action, from);
                if (p == std::string::npos) break;
                size_t best = std::string::npos;
                if (t.objects.empty()) {
                    best = GENERIC;
                } else {
                    // Only look for the object inside the same sentence as the action word,
                    // so "Peel the potatoes and cut them" means cutting potatoes.
                    size_t sentenceStart = text.find_last_of(".!?;", p);
                    sentenceStart = (sentenceStart == std::string::npos) ? 0 : sentenceStart + 1;
                    size_t sentenceEnd = text.find_first_of(".!?;", p);
                    if (sentenceEnd == std::string::npos) sentenceEnd = text.size();
                    for (const std::string& object : t.objects) {
                        for (size_t o = findWord(text, object, sentenceStart); o != std::string::npos && o < sentenceEnd;
                             o = findWord(text, object, o + 1)) {
                            size_t d = (o >= p) ? o - p : (p - o) + 15; // an object after the verb is slightly preferred
                            if (d <= MAX_DISTANCE) best = std::min(best, d);
                        }
                    }
                }
                if (best != std::string::npos) hits.push_back({p, best, i});
                from = p + action.size();
            }
        }
    }

    // Order: by position in the text, then the best object distance, then file order.
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        if (a.position != b.position) return a.position < b.position;
        if (a.distance != b.distance) return a.distance < b.distance;
        return a.index < b.index;
    });

    std::vector<const Technique*> result;
    size_t lastPosition = std::string::npos;
    for (const Hit& hit : hits) {
        if (hit.position == lastPosition) continue; // only the best technique for each action word
        lastPosition = hit.position;
        const Technique* t = &techniques_[hit.index];
        // A general technique (no objects) may only be the first clip, never an extra one.
        if (!result.empty() && t->objects.empty()) continue;
        bool already = false;
        for (const Technique* chosen : result) {
            if (chosen->animationFile == t->animationFile) already = true;
        }
        if (!already) result.push_back(t);
        if (result.size() >= maxClips) break;
    }
    return result;
}
