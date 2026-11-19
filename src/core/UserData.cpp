// UserData.cpp - pantry, favorites, shopping list, history and settings + their file storage.
// All files use one record per line with fields separated by '|', so they are easy to read by hand.
#include "UserData.h"
#include "StringUtils.h"

#include <algorithm>
#include <fstream>

// Splits a stored line by '|' keeping empty fields.
static std::vector<std::string> fieldsOf(const std::string& line) {
    std::vector<std::string> fields;
    size_t start = 0;
    while (true) {
        size_t bar = line.find('|', start);
        fields.push_back(trim(line.substr(start, bar - start)));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return fields;
}

// Reads all useful lines (not empty, not comments) of a file.
static bool readLines(const std::string& path, std::vector<std::string>& lines) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (!line.empty() && line[0] != '#') lines.push_back(line);
    }
    return true;
}

// ======================= Pantry =======================

bool Pantry::add(const std::string& name, const std::string& expiry, const std::string& today) {
    for (PantryItem& item : items_) {
        if (item.name == name) {
            if (!expiry.empty()) item.expiry = expiry;
            return false;
        }
    }
    items_.push_back({name, expiry, today});
    return true;
}

bool Pantry::remove(const std::string& name) {
    for (size_t i = 0; i < items_.size(); i++) {
        if (items_[i].name == name) {
            items_.erase(items_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

bool Pantry::has(const std::string& name) const { return get(name) != nullptr; }

const PantryItem* Pantry::get(const std::string& name) const {
    for (const PantryItem& item : items_) {
        if (item.name == name) return &item;
    }
    return nullptr;
}

bool Pantry::setExpiry(const std::string& name, const std::string& expiry) {
    for (PantryItem& item : items_) {
        if (item.name == name) {
            item.expiry = expiry;
            return true;
        }
    }
    return false;
}

std::vector<PantryItem> Pantry::expiringWithin(int days, const std::string& today) const {
    std::vector<PantryItem> result;
    for (const PantryItem& item : items_) {
        if (!item.expiry.empty() && daysBetween(today, item.expiry) <= days) result.push_back(item);
    }
    std::sort(result.begin(), result.end(),
              [](const PantryItem& a, const PantryItem& b) { return a.expiry < b.expiry; });
    return result;
}

bool Pantry::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal pantry: name | expiry date | date added\n";
    for (const PantryItem& item : items_) {
        file << item.name << " | " << item.expiry << " | " << item.added << "\n";
    }
    return true;
}

bool Pantry::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    items_.clear();
    for (const std::string& line : lines) {
        std::vector<std::string> f = fieldsOf(line);
        PantryItem item;
        item.name = normalizeName(f[0]);
        if (item.name.empty() || has(item.name)) continue;
        if (f.size() > 1 && isValidDate(f[1])) item.expiry = f[1];
        if (f.size() > 2 && isValidDate(f[2])) item.added = f[2];
        items_.push_back(item);
    }
    return true;
}

// ======================= Favorites =======================

bool Favorites::toggle(const std::string& recipeId) {
    if (contains(recipeId)) {
        remove(recipeId);
        return false;
    }
    ids_.push_back(recipeId);
    return true;
}

bool Favorites::contains(const std::string& recipeId) const {
    return std::find(ids_.begin(), ids_.end(), recipeId) != ids_.end();
}

void Favorites::remove(const std::string& recipeId) {
    ids_.erase(std::remove(ids_.begin(), ids_.end(), recipeId), ids_.end());
}

bool Favorites::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal favorite recipe ids\n";
    for (const std::string& id : ids_) file << id << "\n";
    return true;
}

bool Favorites::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    ids_.clear();
    for (const std::string& id : lines) {
        if (!contains(id)) ids_.push_back(id);
    }
    return true;
}

// ======================= Shopping list =======================

bool ShoppingList::add(const std::string& name, const std::string& forRecipe) {
    if (contains(name)) return false;
    items_.push_back({name, forRecipe, false});
    return true;
}

bool ShoppingList::remove(const std::string& name) {
    for (size_t i = 0; i < items_.size(); i++) {
        if (items_[i].name == name) {
            items_.erase(items_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

bool ShoppingList::toggle(const std::string& name) {
    for (ShoppingItem& item : items_) {
        if (item.name == name) {
            item.checked = !item.checked;
            return true;
        }
    }
    return false;
}

int ShoppingList::clearChecked() {
    size_t before = items_.size();
    items_.erase(std::remove_if(items_.begin(), items_.end(), [](const ShoppingItem& i) { return i.checked; }),
                 items_.end());
    return static_cast<int>(before - items_.size());
}

std::vector<std::string> ShoppingList::checkedNames() const {
    std::vector<std::string> names;
    for (const ShoppingItem& item : items_) {
        if (item.checked) names.push_back(item.name);
    }
    return names;
}

bool ShoppingList::contains(const std::string& name) const {
    for (const ShoppingItem& item : items_) {
        if (item.name == name) return true;
    }
    return false;
}

bool ShoppingList::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal shopping list: name | bought (1/0) | for recipe\n";
    for (const ShoppingItem& item : items_) {
        file << item.name << " | " << (item.checked ? 1 : 0) << " | " << item.forRecipe << "\n";
    }
    return true;
}

bool ShoppingList::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    items_.clear();
    for (const std::string& line : lines) {
        std::vector<std::string> f = fieldsOf(line);
        ShoppingItem item;
        item.name = trim(f[0]);
        if (item.name.empty() || contains(item.name)) continue;
        item.checked = f.size() > 1 && f[1] == "1";
        if (f.size() > 2) item.forRecipe = f[2];
        items_.push_back(item);
    }
    return true;
}

// ======================= Cooking history =======================

bool CookingHistory::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal cooking history: date | recipe id | expiring items rescued\n";
    for (const CookedEntry& entry : entries_) {
        file << entry.date << " | " << entry.recipeId << " | " << entry.rescued << "\n";
    }
    return true;
}

bool CookingHistory::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    entries_.clear();
    for (const std::string& line : lines) {
        std::vector<std::string> f = fieldsOf(line);
        if (f.size() < 2 || !isValidDate(f[0]) || f[1].empty()) continue;
        CookedEntry entry;
        entry.date = f[0];
        entry.recipeId = f[1];
        if (f.size() > 2) parseInt(f[2], entry.rescued);
        entries_.push_back(entry);
    }
    return true;
}

// ======================= Settings =======================

bool Settings::hasEquipment(const std::string& tool) const {
    if (tool == "none") return true; // every student can cook "no cook" recipes
    return std::find(equipment.begin(), equipment.end(), tool) != equipment.end();
}

bool Settings::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal Student Mode settings\n";
    file << "assumeStaples = " << (assumeStaples ? 1 : 0) << "\n";
    file << "maxMissing = " << maxMissing << "\n";
    file << "maxMinutes = " << maxMinutes << "\n";
    file << "diet = " << diet << "\n";
    file << "maxBudget = " << maxBudget << "\n";
    file << "equipment = " << join(equipment, ", ") << "\n";
    return true;
}

bool Settings::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    for (const std::string& line : lines) {
        size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        std::string key = trim(line.substr(0, equals));
        std::string value = trim(line.substr(equals + 1));
        int number = 0;
        // Every value is checked; bad values are ignored so the defaults stay.
        if (key == "assumeStaples") assumeStaples = (value == "1");
        else if (key == "maxMissing" && parseInt(value, number) && number >= 0 && number <= 3) maxMissing = number;
        else if (key == "maxMinutes" && parseInt(value, number) && number >= 0) maxMinutes = number;
        else if (key == "diet" && (value == "any" || value == "vegetarian" || value == "vegan")) diet = value;
        else if (key == "maxBudget" && parseInt(value, number) && number >= 0) maxBudget = number;
        else if (key == "equipment") equipment = split(value, ',');
    }
    return true;
}

// ======================= Ratings =======================

bool RatingBook::rate(const std::string& recipeId, const std::string& username, int stars) {
    if (stars < 1 || stars > 5 || recipeId.empty() || username.empty()) return false;
    stars_[recipeId][username] = stars;
    return true;
}

void RatingBook::removeRecipe(const std::string& recipeId) { stars_.erase(recipeId); }

void RatingBook::removeUser(const std::string& username) {
    for (auto& recipe : stars_) recipe.second.erase(username);
}

int RatingBook::ratingOf(const std::string& recipeId, const std::string& username) const {
    auto r = stars_.find(recipeId);
    if (r == stars_.end()) return 0;
    auto u = r->second.find(username);
    return u == r->second.end() ? 0 : u->second;
}

int RatingBook::count(const std::string& recipeId) const {
    auto r = stars_.find(recipeId);
    return r == stars_.end() ? 0 : static_cast<int>(r->second.size());
}

double RatingBook::average(const std::string& recipeId) const {
    auto r = stars_.find(recipeId);
    if (r == stars_.end() || r->second.empty()) return 0;
    int sum = 0;
    for (const auto& pair : r->second) sum += pair.second;
    return static_cast<double>(sum) / static_cast<double>(r->second.size());
}

// ratings.txt: recipe id | username | stars
bool RatingBook::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# recipe id | username | stars (1-5)\n";
    for (const auto& recipe : stars_) {
        for (const auto& user : recipe.second) file << recipe.first << " | " << user.first << " | " << user.second << "\n";
    }
    return true;
}

bool RatingBook::load(const std::string& path) {
    std::vector<std::string> lines;
    if (!readLines(path, lines)) return false;
    stars_.clear();
    for (const std::string& line : lines) {
        std::vector<std::string> f = fieldsOf(line);
        int stars = 0;
        if (f.size() >= 3 && parseInt(f[2], stars)) rate(f[0], f[1], stars); // rate() rejects bad values
    }
    return true;
}
