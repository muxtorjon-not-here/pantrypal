# PantryPal: Final Project Report

**Course:** Computer Programming (4-CPR-10-386), School of Engineering, Central Asian University, Fall 2026-2027
**Team:** Byte Bites
**Members:** Muxtorjon Mo'ydinov (260384, Lead Programmer) · Shoxjahon Qo'shoqov (260455, Data and Testing) · Husayn Muhammadyahyoyev (260445, Interface and Documentation)  
**GitHub:** https://github.com/muxtorjon-not-here/pantrypal · **Live site:** https://pantrypal-9650.onrender.com


---

## 1. Introduction and problem statement

Most recipe websites start from a dish: you choose "plov" and then find out what to buy. Students start from the
other end: a half-empty fridge, a small budget and little time. This leads to three problems we described in our
idea presentation:

1. **Recipes start from a dish**, but students need to know what they can make *from what they already have*.
2. **Wasted food and money**: ingredients go unused and spoil, or students order delivery instead of cooking.
3. **First-time cooks need clarity**: short, ordered steps instead of a long blog post.

PantryPal solves this by starting from the ingredients. The user picks what they have and the program lists the
meals they can cook now, plus meals that need only one or two more items, with clear numbered steps.

## 2. Target users

University students who cook for themselves, especially dorm and shared-flat residents with:
- a tight budget and little time,
- few ingredients and few tools (often no oven, sometimes only a microwave or kettle),
- the goal of spending more time studying and less time in queues or waiting for delivery.

## 3. Proposed solution and tools

PantryPal is a **C++17** program. The main logic (data structures, matching, typo correction, filtering, prices,
validation, saving and loading) is written by us in C++ and shared by two front ends:

| Front end | How it works |
|---|---|
| **Website** | Our own HTTP server written in C++ with sockets serves an HTML/CSS/JavaScript interface. The browser only shows data and sends clicks; every decision is made by the C++ code. |
| **Console program** | A text menu that follows the program-flow slide exactly. |

**Tools:** C++17 (g++ / MinGW, CLion), text files for data, HTML/CSS/JavaScript for the browser interface,
Git for version control. No external C++ libraries are used.

## 4. Features: promised and delivered

| Feature (from slide 3) | Promised | Delivered |
|---|---|---|
| Ingredient Picker | Choose from a list or type; typos and unknown items handled | Category list with 83 ingredients; typing with autocomplete; typo correction with edit distance; plurals; Uzbek and Russian names; "Did you mean…?" for ambiguous input; unknown items rejected with a message |
| Smart Matcher | Recipes you can cook now and ones missing 1-2 ingredients | Exactly this, sorted ready-first then fewest missing, with a match percentage; basics (salt, oil, pepper, water) can be assumed |
| Step-by-step Cooking | Ingredient list and numbered steps | Ingredient list with have/missing/basic status and prices, numbered steps **with animated step pictures chosen by the C++ program**, exact step timers (minutes or seconds) and a YouTube video link for Uzbek dishes, step timers, full-screen Cook Mode with keyboard navigation |
| Save and Load | Pantry and favorites saved to files | Pantry, favorites, shopping list, history, settings and user recipes are all saved after every change and loaded at start |
| Student Mode | Filter by time and diet; missing items as a shopping list | Time, diet, number of missing items, maximum extra spend, available equipment; shopping list with price estimates |

**Extra features (beyond the plan):** animated pictures for each step, YouTube cooking videos for Uzbek dishes and real photos of every dish, expiry dates with "use soon" ranking, cooking history and statistics
(streak, items rescued, money saved), adding your own recipes, equipment filter, "move bought items to pantry",
surprise-me button, dark mode and a mobile layout. The recipe book has **78 recipes** (33 Uzbek) (the plan promised 40+).

Screenshots of these features are in section 11 (User guide).

## 5. Program flow

### 5.1 Main menu (console version)
```
START
  load ingredients, recipes and all user files
  REPEAT
      show "use soon" warning if any pantry item expires within 3 days
      show menu: 1 Pick ingredients · 2 Find recipes · 3 Favorites · 4 Shopping list
                 5 Student Mode filters · 6 My cooking stats · 0 Save and exit
      read choice; IF not a number from 0 to 6 THEN print message and ask again
      SWITCH choice
          1..6: run the chosen feature, then come back to the menu
          0:    save all files and END
```

### 5.2 Key feature: Find recipes (Smart Matcher)
```
FIND RECIPES(pantry, settings)
  results = empty list
  FOR EACH recipe IN recipe book
      missing = 0
      FOR EACH ingredient IN recipe
          IF ingredient is optional: skip
          IF pantry has it: have++
          ELSE IF it is a basic (salt, oil…) AND "assume basics" is on: have++
          ELSE: missing++, add its price to missingCost
          IF pantry item expires within 3 days: expiringUsed++
      IF missing <= settings.maxMissing
         AND recipe.minutes <= settings.maxMinutes (if set)
         AND diet, budget and equipment filters pass
         AND recipe matches the search text
      THEN add recipe to results
  SORT results by: fewest missing → most expiring items used → highest match % → shortest time → name
  SHOW "Ready to cook" (missing = 0), then "Missing a few items"
  user picks a recipe → show ingredients and numbered steps
```

### 5.3 Understanding a typed ingredient
```
RESOLVE(text)
  clean = lowercase, trim, single spaces
  IF clean is empty → "empty"
  IF clean equals a name or alias → "exact"
  IF singular(clean) equals a name or alias → "exact"          (tomatoes → tomato)
  FOR EACH ingredient: distance = smallest edit distance to its name and aliases
  allowed typos = 0 (≤3 letters), 1 (≤5), 2 (≤9), 3 (longer)
  IF exactly one best candidate within allowed typos → "corrected" (chiken → chicken)
  ELSE IF some candidates are close or start with the text → "suggestions" (tom → tomato, tomato paste)
  ELSE → "unknown"
```

## 6. Design

### 6.1 Architecture
```
Browser (HTML/CSS/JS) ──HTTP──▶ C++ web server (Http, Api, Json) ──┐
Console menu ─────────────────────────────────────────────────────┼──▶ C++ core (PantryPalApp) ──▶ text files
Unit tests ───────────────────────────────────────────────────────┘
```
Both front ends call the same `PantryPalApp` class, so the website and the console always behave identically, and
the tests check the same code that users run.

### 6.2 Main data structures
```cpp
struct Ingredient       { string name, category, buyUnit; int priceUzs; bool staple; vector<string> aliases; };
struct RecipeIngredient { string name, amount; bool optional; };
struct Step             { string text; int timerMinutes; };
struct Recipe           { string id, name, icon, cuisine, description, difficulty; int minutes, servings;
                          vector<string> equipment, tags; vector<RecipeIngredient> ingredients;
                          vector<Step> steps; bool userCreated; };
struct PantryItem       { string name, expiry, added; };
struct ShoppingItem     { string name, forRecipe; bool checked; };
struct CookedEntry      { string date, recipeId; int rescued; };
struct Settings         { bool assumeStaples; int maxMissing, maxMinutes, maxBudget; string diet; vector<string> equipment; };
struct MatchResult      { const Recipe* recipe; vector<IngredientCheck> checks; vector<string> missing;
                          int requiredCount, haveCount, percent, expiringUsed, missingCost; string diet; };
```
Classes: `IngredientCatalog`, `RecipeBook`, `Pantry`, `Favorites`, `ShoppingList`, `CookingHistory`,
`PantryPalApp`, `HttpServer`, `Api`, `JsonWriter`.

### 6.3 Algorithms
- **Edit distance (Levenshtein)** in `StringUtils.cpp`: dynamic programming that counts the minimum number of
  single-letter insertions, deletions and replacements between two words. Only two rows of the table are kept.
- **Matching** in `Matcher.cpp`: nested loops over recipes and their ingredients; each pantry lookup is a linear
  search over a vector (fast enough for 78 recipes and 83 ingredients).
- **Sorting** with `std::sort` and our own comparison function `betterMatch`.
- **Community ranking** in `Community.cpp`: likes, dislikes and star ratings become votes; the **Wilson score lower bound** (95 %) ranks recipes so that 40 likes out of 45 beat 1 like out of 1. "For you" adds small bonuses for comments, newness and how many of the ingredients the viewer already has.
- **Translations** in `Translations.cpp`: `std::map` look-ups by recipe id and ingredient name; amounts are translated word
  by word, always taking the longest known phrase ("a pinch" before "a") and only whole words.
- **Diet detection**: a recipe is "meat" if any required ingredient is in the meat/fish category, "vegetarian" if it
  has dairy, egg or honey, otherwise "vegan". Diets are therefore never typed by hand and cannot be wrong.

### 6.4 Choosing an animation for each step
`TechniqueLibrary` (`Techniques.cpp`) loads 52 techniques from `data/techniques.txt`. For each step it looks for an action word ("peel", "fry") with an object word in the same sentence, keeps at most two matches in text order, and skips any animation that shows equipment the recipe does not use (no frying pan in a microwave recipe). If nothing fits, no picture is shown: no picture is better than a wrong one. Steps that have a real video clip (`media/videos/<recipe-id>/step-<N>.mp4`, found by `Api::stepVideoUrl()`) show the clip instead.

Step timers are stored in seconds and written in `recipes.txt` as minutes (`| 5`), seconds (`| 45s`) or `| 1:30`, so a step that says "45 seconds" gets a 45-second timer.

### 6.5 Files
Every file is plain text with one record per line (`name | value | value`) or `key = value` blocks for recipes.
Reading uses `ifstream` + `getline`; writing uses `ofstream`. Every change on the website is saved immediately,
so data survives even if the window is closed suddenly. See the README for the exact formats.

## 7. C++ concepts used

| Feature | Concepts planned (slide 5) | Concepts actually used | Where |
|---|---|---|---|
| Main menu and validation | Loops, switch, functions, input checks | `while` loops, `switch`, `readInt()` that re-asks until valid, `parseInt()` that never throws | `console/main_console.cpp`, `StringUtils.cpp` |
| Ingredient picker | Strings, arrays/vectors, loops | `std::string`, `vector`, string normalisation, plural rules, edit distance (2-D DP) | `Ingredient.cpp`, `StringUtils.cpp` |
| Smart matcher | Structures, nested loops, sorting | `struct MatchResult`, nested loops, `std::sort` with comparator, enums | `Matcher.cpp` |
| Step-by-step cooking | Arrays of structures, strings | `vector<Step>`, `vector<RecipeIngredient>` | `Recipe.h` |
| Save and load data | File handling | `ifstream`, `ofstream`, `getline`, parsing with error reporting by line number | `UserData.cpp`, `Recipe.cpp`, `Ingredient.cpp` |
| Student mode | Conditionals, vectors, functions | `passesFilters()`, `Settings` struct | `Matcher.cpp`, `UserData.cpp` |
| Step animations (extra) | – | structures, vectors, string searching, sorting with a comparator | `Techniques.cpp` |
| Website (extra) | – | classes, `std::map`, sockets, `std::thread`, `std::mutex`, `std::function`, preprocessor `#ifdef` for Windows/Linux | `web/*.cpp` |
| Testing (extra) | – | macros, functions, `std::filesystem` temp folders | `tests/tests.cpp` |

## 8. Input validation and error handling

| Situation | What happens |
|---|---|
| Menu choice `abc`, `9`, empty | "Please enter a number from 0 to 6." and the menu asks again |
| Ingredient typo `chiken` | Corrected to `chicken` (console asks "Did you mean…?" first) |
| Ambiguous `tom` | Suggestions: tomato, tomato paste |
| Unknown `dragonfruit` | Clear message, nothing added |
| Expiry `2026-02-30` or `tomorrow` | Rejected: "Expiry date must look like 2026-12-31." |
| Settings out of range (`maxMissing=99`, `diet=carnivore`) | Rejected by the server; bad values in the file fall back to defaults |
| New recipe with negative time, unknown ingredient, no steps | All problems listed at once; nothing saved |
| Broken line in `recipes.txt` | That recipe is skipped, the exact line is reported, everything else loads |
| Missing user files on first run | Program starts with an empty pantry |
| Request over 1 MB / malformed request / `../` path | 413 / 400 / 403, server keeps running |
| Port 8080 already used | Server tries 8081, 8082, … automatically |
| Input stream closed (Ctrl+Z) in console | Data is saved and the program exits normally |

## 9. Testing

### 9.1 Automatic tests
`tests/tests.cpp` contains **829 checks** in 23 groups, all passing:

| Group | Examples of what is checked |
|---|---|
| String helpers and dates | trim, plurals, edit distance, `parseInt("12abc")` fails safely, leap years, invalid months |
| Ingredient resolver | exact, alias, plural, typo, ambiguous, unknown, empty input |
| Recipe and catalog files | valid recipes load; bad number, unknown ingredient, no steps, duplicate id, missing `[end]` all reported with the line |
| Smart Matcher | ready-first order, expiring items, assume basics on/off, every Student Mode filter |
| User data files | pantry, favorites, shopping list, settings round-trip; bad settings fall back to defaults |
| App workflow | missing → shopping list → bought → pantry → cooked → stats; data survives a restart |
| HTTP, JSON and website API | malformed requests, path traversal blocked, JSON escaping, sign up / log in / 401 / 403 / CSRF |
| Accounts and security | password rules, SHA-256 / HMAC / PBKDF2 official test vectors, sessions, 5 wrong passwords lock the account |
| Step timers and animations | "5" = 300 s, "45s", "1:30"; eggplant is not egg; no pan in a microwave recipe |
| Community and languages | one vote per person, comment rules, Wilson ranking; every recipe has Russian and Uzbek steps |
| Real data files | all 78 recipes and 83 ingredients load with zero errors; exactly 30 recipes are public |

### 9.2 Manual test cases (website)
| # | Input / steps | Expected output | Actual output | Pass? |
|---|---|---|---|---|
| 1 | Add `tomatos`, `chiken`, `tuxum`, `green onions` | tomato, chicken, egg, green onion added | As expected | Pass |
| 2 | Add `tom` | Suggestions tomato / tomato paste | As expected | Pass |
| 3 | Set tomato expiry to tomorrow | Red "1d left" badge; "Use soon" on home; tomato recipes ranked first with 🕒 | As expected | Pass |
| 4 | Recipes page with eggs, tomato, onion | Tomato Omelette and Achichuk "Ready"; Shakshuka "Missing 3" | As expected | Pass |
| 5 | Switch diet to Vegan | Only vegan recipes remain | As expected | Pass |
| 6 | Untick Stove | Only microwave, kettle and no-cook recipes remain | As expected | Pass |
| 7 | Shakshuka → "Add 3 missing items" | Shopping badge 3, items marked "on shopping list" | As expected | Pass |
| 8 | Tick garlic → "Move bought items to pantry" | Garlic in pantry, removed from list | As expected | Pass |
| 9 | Cook Mode, start 5-min timer, arrows, Finish | Timer counts down, steps change, "I cooked this" dialog | As expected | Pass |
| 10 | Save cooked with "remove used ingredients" | History +1, rescued 1, streak 1, used items removed | As expected | Pass |
| 11 | Add recipe with `dragon fruit` | Error listed, recipe not saved | As expected | Pass |
| 12 | Close and restart the server | Pantry, list, favorites, history still there | As expected | Pass |
| 13 | Microwave Scrambled Eggs → step 2 | Microwave animation, 45 s timer (no frying pan) | As expected | Pass |
| 14 | Sign up with mismatched or weak password | Clear error, no account created | As expected | Pass |
| 15 | Upload a JPEG as a step video | "Step videos must be MP4, WebM, MOV, MKV or WMV files." | As expected | Pass |

## 10. Results and benefits

- **Less food waste:** the "use soon" ranking and the rescued-items counter push users to cook what is about to spoil.
- **Saves money and time:** cooking from the pantry avoids extra shop trips; the budget filter and price estimates
  show what a missing item will cost before you go out. My Kitchen estimates savings compared with delivery.
- **More confidence:** short numbered steps, timers and Cook Mode make first-time cooking less stressful.

## 11. User guide

### 11.1 Compile and run
PantryPal needs only a C++17 compiler (`g++` from MinGW-w64, included with CLion). No libraries have to be installed.

| Step | Windows | Linux / macOS / Git Bash |
|---|---|---|
| Build all three programs | `build.bat` | `sh build.sh` |
| Website | `build\pantrypal_server.exe`, then open http://localhost:8080 | `./build/pantrypal_server --open` |
| Console program | `build\pantrypal_console.exe` | `./build/pantrypal_console` |
| Automatic tests | `build\pantrypal_tests.exe` → `829 checks passed, 0 failed.` | `./build/pantrypal_tests` |

The easiest way on Windows is to double-click `run.bat`: it builds everything the first time and opens the website.
The same program also runs online at https://pantrypal-9650.onrender.com (the free server sleeps, so the first visit
can take about a minute).

### 11.2 Using the website
1. **Sign up** with a username and a password (twice). Every user gets their own pantry and files.
2. **Pantry:** type an ingredient (typos and Uzbek or Russian names are fine) or tap it in the quick-pick list. You can add an expiry date.
3. **Recipes:** PantryPal shows the recipes you can cook now first, then the ones missing one or two items. The Student
   Mode panel on the left filters by time, diet, number of missing items, budget and equipment.
4. **Recipe page:** ingredients you have are ticked, missing ones show their price. "Add missing items" puts them on the shopping list.
5. **Shopping list:** tick what you bought, then move it to the pantry with one click.
6. **Cook mode:** one step at a time with a timer and a video clip or animation. At the end, "I cooked this" saves the
   meal to your history and can remove the used ingredients from the pantry.
7. **Invalid input** is always answered with a clear message and nothing is changed.

Figures 1 to 6 show these pages.

![The pantry page: ingredients you have, with expiry dates](screenshots/pantry.jpg)
![Recipes for you: "Ready to cook" first, then "Missing a few items"](screenshots/recipes.jpg)
![A recipe page with have/missing ingredients and numbered steps](screenshots/recipe.jpg)
![The shopping list with an estimated total in so'm](screenshots/shopping.jpg)
![Cook mode: one step, a video clip and a 5-minute timer](screenshots/cook.jpg)
![An unknown ingredient ("dragonfruit") is refused with a message](screenshots/invalid.jpg)

### 11.3 Console program and tests
The console program uses the same C++ core and follows the main-menu flowchart in section 5.1. A wrong menu choice
such as `abc` prints "Please enter a number from 0 to 6." and the menu asks again.

![The console program: menu, typo correction and invalid menu input](screenshots/console.jpg)

![The test program: 829 checks passed, 0 failed](screenshots/tests.jpg)

## 12. Challenges and future work

### 12.1 Challenges and how we solved them
| Challenge | Solution |
|---|---|
| Messy input: typos, plurals, Uzbek and Russian names | `normalizeName`, aliases and Levenshtein distance; ask "Did you mean…?" when two answers are equally close |
| Wrong step pictures: "eggplant" matched "egg", a pan in a microwave recipe | Whole-word matching, object word in the same sentence, equipment filter; no picture is better than a wrong one |
| One bad line in a file could stop loading | The parser collects problems per recipe, skips only that recipe and reports the file and line number |
| Timers: "45 seconds" got a 1-minute timer | Timers are stored in seconds and written as `5` (minutes), `45s` or `1:30` |
| Many users at once on a multi-threaded server | A thread per connection, one `std::mutex` for the data, a folder per user |
| Free hosting deletes files at every restart | The C++ server backs up its state to a private git repository and restores it at start-up |

### 12.2 Limitations and future work
- Prices are fixed estimates; a future version could update them from a shop's website.
- Quantities are not compared (having 1 egg counts the same as having 6). Adding numeric quantities and units
  would make matching more precise.
- Accounts are stored in text files, which is fine for a class-sized site; a big public site would need a database
  and a thread pool.
- 48 of the 78 recipes are still hidden until their step videos are ready.
- Free hosting sleeps after 15 minutes without visitors; the first visit afterwards takes about a minute.
- Suggestions based on what the user cooked before.

## 13. Team plan and contributions

| Week | Milestone (from slide 6) | Status |
|---|---|---|
| 7 | Plan and data: recipe file format and structures | Done (`Recipe.h`, `data/*.txt`) |
| 8-9 | Console core: menu, picker and matcher | Done (`main_console.cpp`, `Matcher.cpp`, `Ingredient.cpp`) |
| 10-11 | Cook and save: steps, favorites, files, filters | Done (`UserData.cpp`, Student Mode) |
| 12-13 | Web UI and tests: 40+ recipes, testing, report | Done (web server and interface, 78 recipes, accounts and owner panel, 829 tests, online on Render) |
| 14 | Final demo, report, presentation, poster | Done (presentation on 3 December, exhibition on 10 December) |

| Member | Main responsibilities |
|---|---|
| Muxtorjon Mo'ydinov (260384), Lead Programmer | Smart Matcher, main menu, C++ core design, web server |
| Shoxjahon Qo'shoqov (260455), Data and Testing | Ingredient and recipe files, save/load code, automatic and manual tests |
| Husayn Muhammadyahyoyev (260445), Interface and Documentation | Browser interface, README, this report, presentation |

## 14. Use of AI tools

As the course rules require, we acknowledge that we used AI assistants during the project: Claude (Anthropic) helped
with writing and reviewing parts of the code, the tests and the documentation, and Google Flow (Veo) generated the
short step video clips. Every part of the program was read, tested and changed by our team, and each member can
explain any part of the code.

## 15. References

1. cppreference.com: C++ standard library reference (`std::vector`, `std::map`, `std::sort`, `std::thread`, file streams).
2. V. I. Levenshtein, "Binary codes capable of correcting deletions, insertions and reversals", 1966 (edit distance).
3. E. Miller, "How Not To Sort By Average Rating", evanmiller.org, 2009 (Wilson score ranking).
4. NIST FIPS 180-4 (SHA-256); RFC 2104 and RFC 4231 (HMAC); RFC 8018 (PBKDF2), used for password hashing and its test vectors.
5. RFC 9110, "HTTP Semantics" (our own HTTP server).
6. Wikimedia Commons: dish photos (license per photo in `web/media/credits.json`).
7. Render documentation (render.com/docs): free Docker hosting.
8. Course materials, Computer Programming (4-CPR-10-386), Central Asian University, Fall 2026.

## 16. Conclusion

PantryPal meets every requirement of the project scope: it is written in C++ with our own program logic; it uses
functions, arrays/vectors, strings, structures and classes, file handling, loops, conditionals and sorting; it
checks all user input without crashing; and it saves and reloads its data from files. It delivers all five
features from our idea presentation and adds expiry tracking, statistics, custom recipes, three languages and a full website.
