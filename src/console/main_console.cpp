// main_console.cpp - PantryPal console version.
// This follows the "Program flow" slide exactly:
//   START -> show menu, re-ask until the choice is valid -> run the chosen feature -> back to menu
//   0 -> save and END
// It uses the same C++ core as the website, so both versions always behave the same way.
#include "../core/PantryPal.h"
#include "../core/StringUtils.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

// ======================= input helpers (never crash on bad input) =======================

// Reads one line. If the input stream ends (Ctrl+Z / Ctrl+D) we save and exit cleanly.
static PantryPalApp* gApp = nullptr;

static std::string readLine(const std::string& prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) {
        std::cout << "\nInput closed. Saving and exiting...\n";
        if (gApp != nullptr) gApp->saveAll();
        std::exit(0);
    }
    return trim(line);
}

// Re-asks until the user types a whole number between min and max.
static int readInt(const std::string& prompt, int min, int max) {
    while (true) {
        std::string text = readLine(prompt);
        int value = 0;
        if (parseInt(text, value) && value >= min && value <= max) return value;
        std::cout << "  Please enter a number from " << min << " to " << max << ".\n";
    }
}

static bool readYesNo(const std::string& prompt) {
    while (true) {
        std::string answer = toLower(readLine(prompt + " (y/n): "));
        if (answer == "y" || answer == "yes") return true;
        if (answer == "n" || answer == "no") return false;
        std::cout << "  Please answer y or n.\n";
    }
}

static void pause() { readLine("\nPress Enter to continue..."); }

static void printTitle(const std::string& title) {
    std::cout << "\n==================================================\n";
    std::cout << "  " << title << "\n";
    std::cout << "==================================================\n";
}

static std::string money(long long uzs) { return formatThousands(uzs) + " so'm"; }

// ======================= 1. Pick ingredients =======================

static void showPantry(const PantryPalApp& app) {
    if (app.pantry.size() == 0) {
        std::cout << "  Your pantry is empty.\n";
        return;
    }
    std::string today = app.today();
    int number = 1;
    for (const PantryItem& item : app.pantry.items()) {
        std::cout << "  " << number++ << ". " << item.name;
        if (!item.expiry.empty()) {
            int days = daysBetween(today, item.expiry);
            if (days < 0) std::cout << "  (EXPIRED " << -days << " day(s) ago)";
            else if (days <= EXPIRING_SOON_DAYS) std::cout << "  (use soon: " << days << " day(s) left)";
            else std::cout << "  (expires " << item.expiry << ")";
        }
        std::cout << "\n";
    }
}

// Asks for an ingredient name and uses the typo-tolerant resolver. Returns "" if cancelled.
static std::string askIngredient(const PantryPalApp& app, const std::string& prompt) {
    while (true) {
        std::string input = readLine(prompt);
        if (input.empty()) return "";
        ResolveResult result = app.catalog.resolve(input);
        if (result.status == ResolveStatus::Exact) return result.match;
        if (result.status == ResolveStatus::Corrected) {
            if (readYesNo("  Did you mean '" + result.match + "'?")) return result.match;
            continue;
        }
        if (result.status == ResolveStatus::Suggestions) {
            std::cout << "  Did you mean:\n";
            for (size_t i = 0; i < result.suggestions.size(); i++)
                std::cout << "    " << i + 1 << ". " << result.suggestions[i] << "\n";
            std::cout << "    0. none of these\n";
            int choice = readInt("  Choose: ", 0, static_cast<int>(result.suggestions.size()));
            if (choice > 0) return result.suggestions[choice - 1];
            continue;
        }
        std::cout << "  Sorry, '" << result.input << "' is not in our ingredient list. Try another name.\n";
    }
}

static std::string askExpiry() {
    while (true) {
        std::string date = readLine("  Expiry date YYYY-MM-DD (Enter to skip): ");
        if (date.empty() || isValidDate(date)) return date;
        std::cout << "  That is not a valid date. Example: 2026-12-31\n";
    }
}

static void pickFromList(PantryPalApp& app) {
    std::vector<std::string> categories = app.catalog.categories();
    std::cout << "\n  Categories:\n";
    for (size_t i = 0; i < categories.size(); i++) std::cout << "    " << i + 1 << ". " << categories[i] << "\n";
    int c = readInt("  Choose a category (0 = back): ", 0, static_cast<int>(categories.size()));
    if (c == 0) return;

    std::vector<std::string> names;
    for (const Ingredient& ingredient : app.catalog.all()) {
        if (ingredient.category == categories[c - 1]) names.push_back(ingredient.name);
    }
    for (size_t i = 0; i < names.size(); i++) {
        std::cout << "    " << i + 1 << ". " << names[i] << (app.pantry.has(names[i]) ? "  [in pantry]" : "") << "\n";
    }
    std::string line = readLine("  Type the numbers you have, separated by spaces or commas: ");
    for (char& ch : line) {
        if (ch == ',') ch = ' ';
    }
    int added = 0;
    for (const std::string& part : split(line, ' ')) {
        int n = 0;
        if (parseInt(part, n) && n >= 1 && n <= static_cast<int>(names.size())) {
            if (app.pantry.add(names[n - 1], "", app.today())) added++;
        } else {
            std::cout << "  Skipped invalid choice '" << part << "'.\n";
        }
    }
    app.savePantry();
    std::cout << "  Added " << added << " item(s).\n";
}

static void pickIngredientsMenu(PantryPalApp& app) {
    while (true) {
        printTitle("1. PICK INGREDIENTS  (" + std::to_string(app.pantry.size()) + " in pantry)");
        std::cout << "  1. Type an ingredient\n  2. Pick from a list\n  3. Remove an ingredient\n";
        std::cout << "  4. Set an expiry date\n  5. Show my pantry\n  6. Clear the pantry\n  0. Back to main menu\n";
        int choice = readInt("Choose: ", 0, 6);
        switch (choice) {
            case 0: return;
            case 1: {
                std::string name = askIngredient(app, "  Ingredient (Enter to cancel): ");
                if (name.empty()) break;
                std::string expiry = askExpiry();
                if (app.pantry.add(name, expiry, app.today())) std::cout << "  Added " << name << ".\n";
                else std::cout << "  " << name << " was already in your pantry" << (expiry.empty() ? ".\n" : "; expiry updated.\n");
                app.savePantry();
                break;
            }
            case 2: pickFromList(app); break;
            case 3: {
                showPantry(app);
                if (app.pantry.size() == 0) break;
                int n = readInt("  Number to remove (0 = cancel): ", 0, static_cast<int>(app.pantry.size()));
                if (n > 0) {
                    std::string name = app.pantry.items()[n - 1].name;
                    app.pantry.remove(name);
                    app.savePantry();
                    std::cout << "  Removed " << name << ".\n";
                }
                break;
            }
            case 4: {
                showPantry(app);
                if (app.pantry.size() == 0) break;
                int n = readInt("  Number of the item (0 = cancel): ", 0, static_cast<int>(app.pantry.size()));
                if (n > 0) {
                    std::string name = app.pantry.items()[n - 1].name;
                    app.pantry.setExpiry(name, askExpiry());
                    app.savePantry();
                }
                break;
            }
            case 5: showPantry(app); pause(); break;
            case 6:
                if (readYesNo("  Remove everything from your pantry?")) {
                    app.pantry.clear();
                    app.savePantry();
                }
                break;
        }
    }
}

// ======================= recipe screens =======================

static void cookStepByStep(const Recipe& recipe) {
    printTitle("COOKING: " + recipe.name);
    for (size_t i = 0; i < recipe.steps.size(); i++) {
        std::cout << "\n  Step " << i + 1 << " of " << recipe.steps.size() << ":\n  " << recipe.steps[i].text << "\n";
        if (recipe.steps[i].timerSeconds > 0)
            std::cout << "  [Timer: " << formatTimer(recipe.steps[i].timerSeconds) << " (minutes, or s = seconds)]\n";
        readLine(i + 1 < recipe.steps.size() ? "  Press Enter for the next step..." : "  Press Enter to finish...");
    }
    std::cout << "\n  Done! Enjoy your meal.\n";
}

static void showRecipe(PantryPalApp& app, const Recipe& recipe) {
    while (true) {
        MatchResult m = app.evaluate(recipe);
        printTitle(recipe.name);
        std::cout << "  " << recipe.description << "\n";
        std::cout << "  " << recipe.minutes << " min | " << recipe.servings << " serving(s) | " << recipe.difficulty
                  << " | " << m.diet << " | needs: " << join(recipe.equipment, ", ") << "\n";
        std::cout << "  You have " << m.haveCount << " of " << m.requiredCount << " required ingredients ("
                  << m.percent << "%)\n\n  INGREDIENTS\n";
        for (const IngredientCheck& c : m.checks) {
            std::string mark;
            switch (c.state) {
                case ItemState::Have: mark = "[x]"; break;
                case ItemState::Staple: mark = "[~]"; break;
                case ItemState::Missing: mark = "[ ]"; break;
                case ItemState::OptionalHave: mark = "(x)"; break;
                case ItemState::OptionalMissing: mark = "( )"; break;
            }
            std::cout << "   " << mark << " " << c.name << (c.amount.empty() ? "" : " - " + c.amount);
            if (c.state == ItemState::OptionalHave || c.state == ItemState::OptionalMissing) std::cout << " (optional)";
            if (c.state == ItemState::Staple) std::cout << " (basic, assumed)";
            if (c.expiringSoon) std::cout << "  <- use soon!";
            std::cout << "\n";
        }
        std::cout << "\n  STEPS\n";
        for (size_t i = 0; i < recipe.steps.size(); i++) {
            std::cout << "   " << i + 1 << ". " << recipe.steps[i].text;
            if (recipe.steps[i].timerSeconds > 0) std::cout << " (timer " << formatTimer(recipe.steps[i].timerSeconds) << ")";
            std::cout << "\n";
        }
        bool favorite = app.favorites.contains(recipe.id);
        std::cout << "\n  1. Cook step by step\n  2. " << (favorite ? "Remove from favorites" : "Add to favorites")
                  << "\n  3. Add missing ingredients to shopping list\n  4. I cooked this (save to history)\n  0. Back\n";
        int choice = readInt("Choose: ", 0, 4);
        if (choice == 0) return;
        if (choice == 1) cookStepByStep(recipe);
        if (choice == 2) {
            std::cout << (app.favorites.toggle(recipe.id) ? "  Saved to favorites.\n" : "  Removed from favorites.\n");
            app.saveFavorites();
        }
        if (choice == 3) {
            int added = app.addMissingToShopping(recipe);
            app.saveShopping();
            std::cout << "  Added " << added << " item(s) to your shopping list.\n";
        }
        if (choice == 4) {
            bool use = readYesNo("  Remove the used ingredients from your pantry?");
            CookedEntry entry = app.markCooked(recipe, use);
            app.saveHistory();
            app.savePantry();
            std::cout << "  Saved! ";
            if (entry.rescued > 0) std::cout << "You rescued " << entry.rescued << " item(s) from going to waste.";
            std::cout << "\n";
        }
    }
}

// Prints a numbered list of matches and lets the user open one.
static void chooseFromMatches(PantryPalApp& app, const std::vector<MatchResult>& matches) {
    if (matches.empty()) {
        std::cout << "  No recipes found. Add more ingredients or relax the Student Mode filters (menu 5).\n";
        pause();
        return;
    }
    // Copy the ids first: the recipe list itself does not change while browsing.
    std::vector<std::string> ids;
    bool printedReady = false, printedAlmost = false;
    for (size_t i = 0; i < matches.size(); i++) {
        const MatchResult& m = matches[i];
        if (m.missing.empty() && !printedReady) {
            std::cout << "\n  READY TO COOK NOW\n";
            printedReady = true;
        }
        if (!m.missing.empty() && !printedAlmost) {
            std::cout << "\n  MISSING ONLY A FEW INGREDIENTS\n";
            printedAlmost = true;
        }
        std::cout << "  " << i + 1 << ". " << m.recipe->name << "  (" << m.recipe->minutes << " min, " << m.diet << ")";
        if (!m.missing.empty()) std::cout << "  missing: " << join(m.missing, ", ") << " ~" << money(m.missingCost);
        if (m.expiringUsed > 0) std::cout << "  * uses " << m.expiringUsed << " item(s) expiring soon";
        std::cout << "\n";
        ids.push_back(m.recipe->id);
    }
    int choice = readInt("\nOpen recipe number (0 = back): ", 0, static_cast<int>(ids.size()));
    if (choice == 0) return;
    const Recipe* recipe = app.recipes.find(ids[choice - 1]);
    if (recipe != nullptr) showRecipe(app, *recipe);
}

// ======================= 2. Find recipes =======================

static void findRecipesMenu(PantryPalApp& app) {
    printTitle("2. FIND RECIPES");
    if (app.pantry.size() == 0) std::cout << "  Tip: your pantry is empty, so only recipes with very few ingredients appear.\n";
    MatchQuery query;
    query.filters = app.settings;
    query.search = readLine("  Search word (Enter = show everything): ");
    chooseFromMatches(app, app.findRecipes(query));
}

// ======================= 3. Favorites =======================

static void favoritesMenu(PantryPalApp& app) {
    printTitle("3. FAVORITES");
    std::vector<MatchResult> matches;
    for (const std::string& id : app.favorites.ids()) {
        const Recipe* recipe = app.recipes.find(id);
        if (recipe != nullptr) matches.push_back(app.evaluate(*recipe));
    }
    if (matches.empty()) {
        std::cout << "  No favorites yet. Open a recipe and choose 'Add to favorites'.\n";
        pause();
        return;
    }
    chooseFromMatches(app, matches);
}

// ======================= 4. Shopping list =======================

static void shoppingMenu(PantryPalApp& app) {
    while (true) {
        printTitle("4. SHOPPING LIST");
        const std::vector<ShoppingItem>& items = app.shopping.items();
        if (items.empty()) std::cout << "  Your shopping list is empty.\n";
        for (size_t i = 0; i < items.size(); i++) {
            const Ingredient* info = app.catalog.find(items[i].name);
            std::cout << "  " << i + 1 << ". [" << (items[i].checked ? "x" : " ") << "] " << items[i].name;
            if (info != nullptr) std::cout << "  (" << info->buyUnit << ", ~" << money(info->priceUzs) << ")";
            if (!items[i].forRecipe.empty()) std::cout << "  for " << items[i].forRecipe;
            std::cout << "\n";
        }
        std::cout << "  Estimated total still to buy: " << money(app.shoppingTotal(true)) << "\n\n";
        std::cout << "  1. Add an item\n  2. Tick / untick an item\n  3. Remove an item\n";
        std::cout << "  4. Move bought items to pantry\n  5. Export list to shopping_list_export.txt\n  0. Back\n";
        int choice = readInt("Choose: ", 0, 5);
        if (choice == 0) return;
        if (choice == 1) {
            std::string name = askIngredient(app, "  Item (Enter to cancel): ");
            if (!name.empty()) std::cout << (app.shopping.add(name, "") ? "  Added.\n" : "  Already on the list.\n");
        }
        if ((choice == 2 || choice == 3) && !items.empty()) {
            int n = readInt("  Item number (0 = cancel): ", 0, static_cast<int>(items.size()));
            if (n > 0) {
                std::string name = items[n - 1].name;
                if (choice == 2) app.shopping.toggle(name);
                else app.shopping.remove(name);
            }
        }
        if (choice == 4) std::cout << "  Moved " << app.moveCheckedToPantry() << " item(s) to your pantry.\n";
        if (choice == 5) {
            std::ofstream out(app.dataDirectory() + "/shopping_list_export.txt");
            out << "PantryPal shopping list (" << app.today() << ")\n\n";
            for (const ShoppingItem& item : items) out << (item.checked ? "[x] " : "[ ] ") << item.name << "\n";
            out << "\nEstimated total: " << money(app.shoppingTotal(false)) << "\n";
            std::cout << "  Saved to " << app.dataDirectory() << "/shopping_list_export.txt\n";
        }
        app.saveShopping();
        app.savePantry();
    }
}

// ======================= 5. Student Mode =======================

static void studentModeMenu(PantryPalApp& app) {
    Settings& s = app.settings;
    while (true) {
        printTitle("5. STUDENT MODE FILTERS");
        std::cout << "  1. Max cooking time:        " << (s.maxMinutes == 0 ? "any" : std::to_string(s.maxMinutes) + " min") << "\n";
        std::cout << "  2. Diet:                    " << s.diet << "\n";
        std::cout << "  3. Max missing ingredients: " << s.maxMissing << "\n";
        std::cout << "  4. Max extra spend:         " << (s.maxBudget == 0 ? "any" : money(s.maxBudget)) << "\n";
        std::cout << "  5. My equipment:            " << (s.equipment.empty() ? "nothing (no-cook only)" : join(s.equipment, ", ")) << "\n";
        std::cout << "  6. Assume basics (salt, oil, pepper, water): " << (s.assumeStaples ? "yes" : "no") << "\n";
        std::cout << "  0. Back\n";
        int choice = readInt("Choose: ", 0, 6);
        if (choice == 0) break;
        if (choice == 1) s.maxMinutes = readInt("  Max minutes (0 = any): ", 0, 1440);
        if (choice == 2) {
            int d = readInt("  1. any  2. vegetarian  3. vegan: ", 1, 3);
            s.diet = d == 1 ? "any" : (d == 2 ? "vegetarian" : "vegan");
        }
        if (choice == 3) s.maxMissing = readInt("  Allowed missing ingredients (0-3): ", 0, 3);
        if (choice == 4) s.maxBudget = readInt("  Max so'm to spend on missing items (0 = any): ", 0, 10000000);
        if (choice == 5) {
            s.equipment.clear();
            for (const std::string& tool : std::vector<std::string>{"stove", "oven", "microwave", "kettle"}) {
                if (readYesNo("  Do you have a " + tool + "?")) s.equipment.push_back(tool);
            }
        }
        if (choice == 6) s.assumeStaples = !s.assumeStaples;
        app.saveSettings();
    }
}

// ======================= 6. Stats =======================

static void statsMenu(PantryPalApp& app) {
    printTitle("6. MY COOKING STATS");
    CookingStats s = app.stats();
    const Recipe* top = app.recipes.find(s.favoriteRecipeId);
    std::cout << "  Meals cooked:          " << s.totalCooked << " (" << s.cookedThisWeek << " this week)\n";
    std::cout << "  Different recipes:     " << s.distinctRecipes << "\n";
    std::cout << "  Cooking streak:        " << s.streakDays << " day(s)\n";
    std::cout << "  Food rescued:          " << s.rescuedItems << " item(s) used before expiring\n";
    std::cout << "  Estimated money saved: " << money(s.estimatedSavings) << " vs. ordering delivery\n";
    if (top != nullptr) std::cout << "  Most cooked:           " << top->name << " (" << s.favoriteRecipeCount << "x)\n";
    std::cout << "\n  Last 7 days:\n";
    for (int i = 0; i < 7; i++) {
        std::cout << "   " << addDays(app.today(), i - 6) << " " << std::string(static_cast<size_t>(s.last7Days[i]) * 2, '#')
                  << " " << s.last7Days[i] << "\n";
    }
    pause();
}

// ======================= main menu =======================

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::string dataDir = "data";
    if (argc > 1) dataDir = argv[1];
    else {
        for (const std::string& candidate : std::vector<std::string>{"data", "../data", "../../data"}) {
            std::ifstream probe(candidate + "/ingredients.txt");
            if (probe.is_open()) {
                dataDir = candidate;
                break;
            }
        }
    }

    PantryPalApp app(dataDir);
    gApp = &app;
    std::vector<std::string> messages;
    if (!app.load(messages)) {
        for (const std::string& m : messages) std::cerr << m << "\n";
        std::cerr << "Could not load data from '" << dataDir << "'. Run the program from the project folder.\n";
        return 1;
    }
    for (const std::string& m : messages) std::cout << "warning: " << m << "\n";

    std::cout << "\n  PANTRYPAL - pick the ingredients you have, get the meals you can cook.\n";
    std::cout << "  " << app.recipes.all().size() << " recipes, " << app.catalog.all().size() << " ingredients loaded.\n";

    while (true) {
        std::vector<PantryItem> expiring = app.pantry.expiringWithin(EXPIRING_SOON_DAYS, app.today());
        printTitle("MAIN MENU");
        if (!expiring.empty()) {
            std::cout << "  ! Use soon:";
            for (const PantryItem& item : expiring) std::cout << " " << item.name;
            std::cout << "\n\n";
        }
        std::cout << "  1. Pick ingredients (" << app.pantry.size() << " in pantry)\n";
        std::cout << "  2. Find recipes\n";
        std::cout << "  3. Favorites (" << app.favorites.ids().size() << ")\n";
        std::cout << "  4. Shopping list (" << app.shopping.items().size() << ")\n";
        std::cout << "  5. Student Mode filters\n";
        std::cout << "  6. My cooking stats\n";
        std::cout << "  0. Save and exit\n";
        int choice = readInt("Choose: ", 0, 6);
        switch (choice) {
            case 1: pickIngredientsMenu(app); break;
            case 2: findRecipesMenu(app); break;
            case 3: favoritesMenu(app); break;
            case 4: shoppingMenu(app); break;
            case 5: studentModeMenu(app); break;
            case 6: statsMenu(app); break;
            case 0:
                std::cout << (app.saveAll() ? "  All data saved. Goodbye!\n" : "  Warning: some files could not be saved.\n");
                return 0;
        }
    }
}
