// UserData.h
// Everything that belongs to the user and must survive closing the program:
// pantry, favorites, shopping list, cooking history and Student Mode settings.
// Each class can save itself to a small text file and load itself back.
#ifndef PANTRYPAL_USER_DATA_H
#define PANTRYPAL_USER_DATA_H

#include <map>
#include <string>
#include <vector>

// ---------------- Pantry ----------------
struct PantryItem {
    std::string name;    // canonical ingredient name
    std::string expiry;  // "YYYY-MM-DD" or "" when unknown
    std::string added;   // date the item was added
};

class Pantry {
public:
    // Returns false if the item is already in the pantry (the expiry is updated instead).
    bool add(const std::string& name, const std::string& expiry, const std::string& today);
    bool remove(const std::string& name);
    bool has(const std::string& name) const;
    bool setExpiry(const std::string& name, const std::string& expiry);
    const PantryItem* get(const std::string& name) const;
    void clear() { items_.clear(); }

    // Items that expire within 'days' days from today (already expired ones included).
    std::vector<PantryItem> expiringWithin(int days, const std::string& today) const;

    const std::vector<PantryItem>& items() const { return items_; }
    size_t size() const { return items_.size(); }

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::vector<PantryItem> items_;
};

// ---------------- Favorites ----------------
class Favorites {
public:
    bool toggle(const std::string& recipeId); // returns true if it is now a favorite
    bool contains(const std::string& recipeId) const;
    void remove(const std::string& recipeId);
    const std::vector<std::string>& ids() const { return ids_; }

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::vector<std::string> ids_;
};

// ---------------- Shopping list ----------------
struct ShoppingItem {
    std::string name;
    std::string forRecipe;  // recipe name that needed it ("" = added by hand)
    bool checked = false;   // bought
};

class ShoppingList {
public:
    bool add(const std::string& name, const std::string& forRecipe); // false if already on the list
    bool remove(const std::string& name);
    bool toggle(const std::string& name);
    int clearChecked();                       // returns how many items were removed
    std::vector<std::string> checkedNames() const;
    bool contains(const std::string& name) const;
    void clear() { items_.clear(); }
    const std::vector<ShoppingItem>& items() const { return items_; }

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::vector<ShoppingItem> items_;
};

// ---------------- Cooking history ----------------
struct CookedEntry {
    std::string date;      // YYYY-MM-DD
    std::string recipeId;
    int rescued = 0;       // pantry items used that were about to expire
};

class CookingHistory {
public:
    void add(const CookedEntry& entry) { entries_.push_back(entry); }
    const std::vector<CookedEntry>& entries() const { return entries_; }
    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::vector<CookedEntry> entries_;
};

// ---------------- Student Mode settings ----------------
struct Settings {
    bool assumeStaples = true;   // treat salt, oil, water, pepper as owned
    int maxMissing = 2;          // 0..3 missing ingredients allowed in results
    int maxMinutes = 0;          // 0 = any time
    std::string diet = "any";    // any, vegetarian, vegan
    int maxBudget = 0;           // max extra money (UZS) for missing items, 0 = any
    std::vector<std::string> equipment = {"stove", "microwave", "kettle"}; // what the student has

    bool hasEquipment(const std::string& tool) const;
    bool save(const std::string& path) const;
    bool load(const std::string& path);
};

// ---------------- Recipe ratings (shared by all users) ----------------
// Every user can give a recipe 1 to 5 stars; giving stars again changes the old rating.
class RatingBook {
public:
    bool rate(const std::string& recipeId, const std::string& username, int stars); // false if stars not 1..5
    void removeRecipe(const std::string& recipeId);
    void removeUser(const std::string& username);
    int ratingOf(const std::string& recipeId, const std::string& username) const; // 0 = not rated
    int count(const std::string& recipeId) const;
    double average(const std::string& recipeId) const;  // 0 when nobody rated it

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::map<std::string, std::map<std::string, int>> stars_; // recipe id -> (username -> stars)
};

#endif
