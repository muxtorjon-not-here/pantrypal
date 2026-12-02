# PantryPal: Final Project Report (draft)

**Course:** Computer Programming (4-CPR-10-386), School of Engineering, Central Asian University, Fall 2026-2027
**Team:** Byte Bites
**Members:** Muxtorjon (260384, Lead Programmer) · Shohjahon (260455, Data and Testing) · Husayn (260445, Interface and Documentation)

> Draft prepared from the finished program. Read it together, change the wording to your own voice,
> and add screenshots where marked **[Screenshot]**.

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
| Ingredient Picker | Choose from a list or type; typos and unknown items handled | Category list with 78 ingredients; typing with autocomplete; typo correction with edit distance; plurals; Uzbek and Russian names; "Did you mean…?" for ambiguous input; unknown items rejected with a message |
| Smart Matcher | Recipes you can cook now and ones missing 1-2 ingredients | Exactly this, sorted ready-first then fewest missing, with a match percentage; basics (salt, oil, pepper, water) can be assumed |
| Step-by-step Cooking | Ingredient list and numbered steps | Ingredient list with have/missing/basic status and prices, numbered steps **with animated step pictures chosen by the C++ program**, exact step timers (minutes or seconds) and a YouTube video link for Uzbek dishes, step timers, full-screen Cook Mode with keyboard navigation |
| Save and Load | Pantry and favorites saved to files | Pantry, favorites, shopping list, history, settings and user recipes are all saved after every change and loaded at start |
| Student Mode | Filter by time and diet; missing items as a shopping list | Time, diet, number of missing items, maximum extra spend, available equipment; shopping list with price estimates |

**Extra features (beyond the plan):** animated pictures for each step, YouTube cooking videos for Uzbek dishes and real photos of every dish, expiry dates with "use soon" ranking, cooking history and statistics
(streak, items rescued, money saved), adding your own recipes, equipment filter, "move bought items to pantry",
surprise-me button, dark mode and a mobile layout. The recipe book has **78 recipes** (33 Uzbek) (the plan promised 40+).

**[Screenshot]** Home page · Pantry page · Recipe results · Recipe detail · Cook Mode · Shopping list · My Kitchen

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
  search over a vector (fast enough for ~50 recipes and ~80 ingredients).
- **Sorting** with `std::sort` and our own comparison function `betterMatch`.
- **Community ranking** in `Community.cpp`: every like is a positive vote, every dislike a negative one and every star
  rating a partly positive vote (5 stars = 1, 1 star = 0). The **Wilson score lower bound** (95 %) of these votes says
  "at least this share of people like it" and punishes small samples, so 40 likes out of 45 rank above 1 like out of 1.
  "For you" adds a discussion bonus (log of the comment count), a freshness bonus that decays exponentially
  (`0.3 · e^(-days/7)`, so a new recipe is seen before it has votes) and a pantry bonus (share of the ingredients the viewer
  already has). Recipes most people dislike get half the score. The list is sorted with `std::stable_sort`.
- **Translations** in `Translations.cpp`: `std::map` look-ups by recipe id and ingredient name; amounts are translated word
  by word, always taking the longest known phrase ("a pinch" before "a") and only whole words.
- **Diet detection**: a recipe is "meat" if any required ingredient is in the meat/fish category, "vegetarian" if it
  has dairy, egg or honey, otherwise "vegan". Diets are therefore never typed by hand and cannot be wrong.

### 6.4 Choosing an animation for each step
`TechniqueLibrary` (`Techniques.cpp`) loads 52 techniques from `data/techniques.txt` (action words, object words, and the
equipment visible in the animation). For each step it finds every action word, checks for an object word within about ten words
in the same sentence, scores the match by distance, sorts the matches by their position in the text and keeps at most two,
so "Peel the potatoes and cut them" shows peeling, then cutting. Animations showing a stove, oven, microwave or kettle are skipped when
the recipe does not use that equipment, so the microwave eggs never show a frying pan. If no clip fits, the website shows the
dish photo: we prefer no picture to a wrong picture. 318 of the 385 steps (83%) get an animation. The 69 animations are small SVG
files drawn from shared parts (one "cut on a board" scene is reused for every vegetable).

On top of that, 341 steps have a real overhead video clip. `Api::stepVideoUrl()` builds the path
`media/videos/<recipe-id>/step-<N>.mp4` and only returns it if the file exists, so the JSON for each step carries either a clip
or an empty string. The page plays the clip (muted, looping, only while visible) and falls back to the animation otherwise.

Step timers are stored in seconds. In `recipes.txt` a timer is written as minutes (`| 5`), seconds (`| 45s`) or `| 1:30`
(`parseTimer` / `formatTimer` in `Recipe.cpp`), so a step that says "45 seconds" no longer gets a one-minute timer.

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
| String helpers | trim, normalise, plurals, edit distance, number formatting, `parseInt("12abc")` fails safely |
| Dates | leap years, invalid months, days between dates across a year boundary |
| Ingredient resolver | exact, alias, plural, typo, ambiguous, unknown, empty input |
| Catalog file | bad lines reported and skipped, missing file reported |
| Recipe parsing | valid recipes load; bad number, unknown ingredient, no steps, duplicate id, missing `[end]` all reported |
| Recipe save/load | user recipe written and read back identically; `|` in names made safe; built-in recipes cannot be deleted |
| Smart Matcher | ready-first order, expiring items, assume basics on/off, every Student Mode filter, browse and search |
| User data files | pantry, favorites, shopping list, settings round-trip; bad settings fall back to defaults |
| App workflow | missing → shopping list → bought → pantry → cooked → stats; data survives a restart |
| HTTP and JSON | request parsing, URL decoding, malformed requests, path traversal blocked, JSON escaping |
| Hidden recipes | `hidden = yes` is read; hide/show survives a restart and an edit; hidden recipes are left out of the list and return 404 for guests and users, staff still see them; only moderators/owner may hide |
| Step timers and links | "5" = 300 s, "45s", "1:30", bad timers rejected, only https YouTube links accepted |
| Step animations | word matching (eggplant is not egg), two clips in order, same-sentence objects, equipment filter (no pan in a microwave recipe), HTTP range requests |
| Security | SHA-256, HMAC-SHA256 and PBKDF2 match the official test vectors (FIPS 180-4, RFC 4231, RFC 7914); random tokens differ; constant-time compare |
| Account rules | username / name / password rules, path tricks like `../etc` rejected, roles parsed |
| Account store | create, duplicate name, one owner only, password never stored in plain text, save/load, damaged lines skipped |
| Sessions and permissions | expiry, wrong token, logout everywhere, only the token hash is saved, 5 wrong passwords lock the account, moderator rights chosen by the owner |
| Ratings | 1-5 only, re-rating replaces, average, save/load, delete a user's ratings |
| Several users | each user has their own pantry; edits to built-in recipes survive a restart and never change `recipes.txt` |
| Website API | sign up / log in / 401 / 403 / staff mode / roles / blocked users / upload type check / CSRF / logout, through the real `Api` class |
| Community and languages | votes (one per person, not on your own recipe), comments (length counted in letters, control characters, 15 s pause), `|` / new lines / `\` in comments survive the file, Wilson ranking order, moderators delete, recipe deletion removes its comments; every shipped recipe has Russian and Uzbek steps with the right count; `X-Lang` / `?lang=en`, search by Russian name; Google redirect sign-in with forged `state`, wrong nonce and other-site POSTs rejected |
| Real data files | all 78 recipes and 83 ingredients load with zero errors; exactly 30 recipes are public; no alias belongs to two ingredients; every animation file exists; at least 80% of steps get one; no animation shows equipment its recipe doesn't use |

### 9.2 Manual test cases (website)
| # | Steps | Expected | Result |
|---|---|---|---|
| 1 | Add `tomatos`, `chiken`, `tuxum`, `green onions` | tomato, chicken, egg, green onion added | Pass |
| 2 | Add `tom` | Suggestions tomato / tomato paste | Pass |
| 3 | Set tomato expiry to tomorrow | Red "1d left" badge; "Use soon" on home; tomato recipes ranked first with 🕒 | Pass |
| 4 | Recipes page with eggs, tomato, onion | Tomato Omelette and Achichuk "Ready"; Shakshuka "Missing 3" | Pass |
| 5 | Switch diet to Vegan | Only vegan recipes remain | Pass |
| 6 | Untick Stove | Only microwave, kettle and no-cook recipes remain | Pass |
| 7 | Shakshuka → "Add 3 missing items" | Shopping badge 3, items marked "on shopping list" | Pass |
| 8 | Tick garlic → "Move bought items to pantry" | Garlic in pantry, removed from list | Pass |
| 9 | Cook Mode, start 5-min timer, arrows, Finish | Timer counts down, steps change, "I cooked this" dialog | Pass |
| 10 | Save cooked with "remove used ingredients" | History +1, rescued 1, streak 1, used items removed | Pass |
| 11 | Add recipe with `dragon fruit` | Error listed, recipe not saved | Pass |
| 12 | Fix and save | Recipe page opens; saved in `user_recipes.txt` | Pass |
| 13 | Close and restart the server | Pantry, list, favorites, history still there | Pass |
| 14 | Phone width 375 px | Bottom navigation, no sideways scrolling | Pass |
| 15 | 100 parallel requests | All answered with 200, server still running | Pass |
| 16 | Fried Potatoes → Cook Mode, step 1 | Peeling animation, then potato-cutting animation, caption follows | Pass |
| 17 | Microwave Scrambled Eggs → step 2 | Microwave animation, 45 s timer (no frying pan) | Pass |
| 18 | Every animation checked in the browser | Each shows what its title says | Pass |
| 19 | Open the site without logging in | Only the log-in / sign-up page | Pass |
| 20 | Sign up with mismatched or weak password | Clear error, no account created | Pass |
| 21 | Owner's first login | Must choose a new password; password containing the username refused | Pass |
| 22 | Owner switches to Owner mode | Admin tab appears; Edit button on recipes | Pass |
| 23 | Owner makes a user a moderator | Role saved, shown in the activity log | Pass |
| 24 | Edit Tomato Omelette (12 min), upload a photo, then remove it | Change saved in `recipe_edits.txt`; original photo returns | Pass |
| 25 | Upload a JPEG as a step video | "Step videos must be MP4, WebM, MOV, MKV or WMV files." | Pass |
| 26 | Owner switches back to User mode | Admin tab and Edit buttons gone; admin API answers 403 | Pass |

## 10. Results and benefits

- **Less food waste:** the "use soon" ranking and the rescued-items counter push users to cook what is about to spoil.
- **Saves money and time:** cooking from the pantry avoids extra shop trips; the budget filter and price estimates
  show what a missing item will cost before you go out. My Kitchen estimates savings compared with delivery.
- **More confidence:** short numbered steps, timers and Cook Mode make first-time cooking less stressful.

## 11. Limitations and future work

- Prices are fixed estimates; a future version could update them from a shop's website.
- Quantities are not compared (having 1 egg counts the same as having 6). Adding numeric quantities and units
  would make matching more precise.
- Accounts are stored in text files, which is fine for a class-sized site; a big public site would need a database.
- There is no e-mail, so a forgotten password is reset by the owner (temporary password) rather than by a mail link.
- Free hosting sleeps after 15 minutes without visitors; the first visit afterwards takes about a minute.
- Recipe photos and a larger recipe book contributed by users.

## 12. Team plan and contributions

| Week | Milestone (from slide 6) | Status |
|---|---|---|
| 7 | Plan and data: recipe file format and structures | Done (`Recipe.h`, `data/*.txt`) |
| 8-9 | Console core: menu, picker and matcher | Done (`main_console.cpp`, `Matcher.cpp`, `Ingredient.cpp`) |
| 10-11 | Cook and save: steps, favorites, files, filters | Done (`UserData.cpp`, Student Mode) |
| 12-13 | Web UI and tests: 40+ recipes, testing, report | Done (web server and interface, 78 recipes, accounts and owner panel, 829 tests, online on Render) |
| 14 | Final demo, report, presentation | This report and `docs/DEMO_SCRIPT.md` |

| Member | Main responsibilities |
|---|---|
| Muxtorjon (Lead Programmer) | Smart Matcher, main menu, C++ core design, web server |
| Shohjahon (Data and Testing) | Ingredient and recipe files, save/load code, automatic and manual tests |
| Husayn (Interface and Documentation) | Browser interface, README, this report |

## 13. Credits
Dish photos: Wikimedia Commons (licenses per photo in `web/media/credits.json`). Step animations: drawn for this project. Step video clips: generated with Google Flow (Veo) for this project. YouTube videos are linked, not copied.

## 14. Conclusion

PantryPal meets every requirement of the project scope: it is written in C++ with our own program logic; it uses
functions, arrays/vectors, strings, structures and classes, file handling, loops, conditionals and sorting; it
checks all user input without crashing; and it saves and reloads its data from files. It delivers all five
features from our idea presentation and adds expiry tracking, statistics, custom recipes and a full website.

## Appendix: how to run
See `README.md`. Short version on Windows: double-click `run.bat`. It opens `http://localhost:8080`.
