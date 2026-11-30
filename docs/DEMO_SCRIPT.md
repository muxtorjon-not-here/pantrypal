# Week 14 demo script (about 5 minutes)

Every member speaks. Practise once with a timer. Start from a **fresh state**: delete the user files in
`data/` (`pantry.txt`, `favorites.txt`, `shopping.txt`, `history.txt`, `settings.txt`, `user_recipes.txt`) and
run `run.bat` before you begin.

## Husayn: problem and interface (≈1 min)
1. Open the home page. Read the tagline: *"Pick the ingredients you have. Get the meals you can cook, with every step."*
2. "Students start from a half-empty fridge, not from a recipe. PantryPal starts from what you have."
3. Point out: it is a website, but the program behind it is our C++ code (show the black server window).

## Muxtorjon: Ingredient Picker and Smart Matcher (≈1.5 min)
1. Pantry page → type `chiken` → *"We understood chiken as chicken."*
2. Type `tuxum` (Uzbek for egg) → added. Type `tom` → *Did you mean tomato / tomato paste?* → click tomato.
3. Give tomato an expiry date of tomorrow → red "1d left" badge.
4. Tap onion, potato, rice in Quick pick.
5. Recipes page → "Ready to cook" first, recipes using the tomato marked 🕒 "expiring soon".
6. Change Student Mode one filter at a time: Vegan → only vegan meals; untick Stove → only microwave, kettle and no-cook meals. Set them back afterwards. Explain that the C++ `passesFilters()` and `std::sort` with `betterMatch()` decide what shows and in which order.

## Shohjahon: cooking, saving and testing (≈1.5 min)
1. Open Shakshuka → have ✓ / missing ! list with prices → "Add missing items" → Shopping list with total.
2. Tick one item → "Move bought items to pantry".
3. Open Fried Potatoes → **Start cooking** → step 1 shows a real video of the potatoes being cut. Press → to see each step's video, start a timer, Finish → "I cooked this".
   Then open Gumma → step 2 has no clip and step 4 shows the drawn animation instead: the C++ server only sends a video link if the file exists.
4. Show **My Kitchen**: meals cooked, items rescued, money saved.
5. Close the server window, run it again, reload: everything is still there. Open `data/pantry.txt` in Notepad to show the file.
6. Run `build\pantrypal_tests.exe`: *743 checks passed, 0 failed.*
7. Accounts: log out, sign up a new user (show the weak-password error first), show their empty pantry. Log in as the owner,
   flip the **User / Owner** switch, open **Admin → Users** (everyone's pantry and history), make the new user a moderator,
   then **Recipes & media → Edit** a recipe's timer and open the **Activity log**.
8. Community: as the new user, **＋ Add a recipe** → it appears on **Community**. Log in as another user, press 👍 and post a
   4-star review. Switch the order between *For you*, *Top rated* and *Newest* and explain the Wilson score + freshness +
   pantry bonus (`src/core/Community.cpp`). Try to like your own recipe → refused by the C++ server.
9. Languages: switch the header picker to **RU** and **UZ** → recipe names, steps and ingredients change (served by C++ from
   `data/translations_*.txt`); type `помидор` in the recipe search.

## Husayn: wrap-up (≈30 s)
1. Optionally show the console version (`build\pantrypal_console.exe`): same core, same menu as our flowchart.
2. Outcomes: less food waste, money and time saved, more confidence for first-time cooks.

---

## Likely questions and short answers

**Where is the C++? Isn't this a JavaScript website?**
All logic is C++ (`src/core`). The browser only displays what the C++ server sends. The same core runs the console
version and the tests. The HTTP server itself is our own C++ code using sockets (`src/web/Http.cpp`).

**How does the program know which animation to show?**
`TechniqueLibrary::forStep()` in `src/core/Techniques.cpp` reads `data/techniques.txt`. It looks for action words ("peel",
"slice", "microwave") and an object word close to it in the same sentence ("potato"), sorts the matches by where they appear
in the text, and keeps at most two. Animations that show a stove, oven, microwave or kettle are skipped if the recipe doesn't use that
equipment. If nothing fits, the dish photo is shown instead of a wrong picture. Before that, `Api::stepVideoUrl()` checks
for a real clip `media/videos/<recipe>/step-<N>.mp4`; if it exists, the video is shown instead of the animation.

**How do you fix typos?**
Levenshtein edit distance (`levenshtein()` in `StringUtils.cpp`), a dynamic-programming table that counts the
letter changes between two words. Short words allow fewer typos. If two ingredients are equally close we ask instead of guessing.

**How are recipes sorted?**
`betterMatch()` in `Matcher.cpp`: fewest missing first, then recipes that use food expiring soon, then higher match
percentage, then shorter time, then name. Passed to `std::sort`.

**What if the recipe file has a mistake?**
The parser reports the file, line and problem, skips only that recipe and loads the rest (tested in `tests.cpp`).

**What happens with wrong input?**
Every number is read with `parseInt()`, which returns false instead of throwing, and the menu asks again. Dates are
checked including leap years. The server answers bad requests with an error message and never crashes.

**How are passwords kept safe?**
They are never stored. `Security.cpp` (our own SHA-256, HMAC and PBKDF2, tested against the official test vectors) stores
a salted hash made with 20 000 rounds. The login cookie is a random 256-bit token; the server keeps only its SHA-256.
Five wrong passwords lock the account for five minutes.

**What can a moderator do?**
Only what the owner ticks in Admin → Moderators. `hasPermission()` in `Accounts.cpp` decides, and every admin endpoint in
`AdminApi.cpp` checks it. Hiding a button in the browser is not enough; the server refuses with 403.

**Why text files and not a database?**
The course covers file handling, the data is small, and text files can be checked and edited by hand.

**How does it handle two browser tabs at once?**
Each connection runs on its own thread; a `std::mutex` in `Api::handle` lets only one request change data at a time.

**How is the diet decided?**
Automatically from ingredient categories (`dietOf()` in `Recipe.cpp`), so nobody can label a meat dish as vegan by mistake.
