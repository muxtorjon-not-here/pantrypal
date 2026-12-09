# PantryPal 🥕

**Pick the ingredients you have. Get the meals you can cook, with every step.**

PantryPal is a C++17 program that turns the ingredients a student already has into meals they can cook.
It runs as a **website** (served by our own C++ web server) and as a **console program**. Both use the same C++ core.

Team **Byte Bites** · Computer Programming (4-CPR-10-386) · Central Asian University · Fall 2026

| Member | Student ID | Role | Leads |
|---|---|---|---|
| Muxtorjon Mo'ydinov | 260384 | Lead Programmer | Smart Matcher, main menu, C++ core, web server |
| Shoxjahon Qo'shoqov | 260455 | Data and Testing | Recipe/ingredient files, save and load, tests |
| Husayn Muhammadyahyoyev | 260445 | Interface and Documentation | Web interface, README, report |

**Live site:** https://pantrypal-9650.onrender.com · **Report:** [docs/ByteBites_Report.pdf](docs/ByteBites_Report.pdf) · **Poster:** [docs/ByteBites_Poster.pdf](docs/ByteBites_Poster.pdf)

## Screenshots

| Pantry (typos and Uzbek names are fine) | Recipes you can cook now |
|---|---|
| ![Pantry](docs/screenshots/pantry.jpg) | ![Recipes](docs/screenshots/recipes.jpg) |
| **Recipe page: have / missing, prices** | **Cook mode with timers and clips** |
| ![Recipe](docs/screenshots/recipe.jpg) | ![Cook mode](docs/screenshots/cook.jpg) |
| **Shopping list** | **Invalid input gets a clear message** |
| ![Shopping list](docs/screenshots/shopping.jpg) | ![Invalid input](docs/screenshots/invalid.jpg) |
| **Console version (same C++ core)** | **829 automatic checks** |
| ![Console](docs/screenshots/console.jpg) | ![Tests](docs/screenshots/tests.jpg) |

### Sample input
Pantry: `tomatos, tuxum, onion` → PantryPal reads them as tomato, egg, onion and shows **Tomato Omelette: ready to cook**, then **Shakshuka: missing 3** (bell pepper, garlic, paprika). Typing `dragonfruit` gives *"Sorry, we don't know "dragonfruit" yet."* and nothing is added.

---

## Quick start

### Windows (easiest)
1. Make sure `g++` is installed (MinGW-w64, or CLion, which includes it; `build.bat` finds CLion's compiler automatically).
2. Double-click **`run.bat`**. It builds everything the first time and opens **http://localhost:8080** in your browser.
3. Keep the black window open while you use the site. Close it (or press Ctrl+C) to stop.

### Linux / macOS / Git Bash
```sh
./build.sh
./build/pantrypal_server --open
```

### CLion / CMake
Open the folder in CLion. It reads `CMakeLists.txt` and gives you three targets:
`pantrypal_server`, `pantrypal_console` and `pantrypal_tests`.
Set the run configuration's **working directory to the project folder** so the programs find `data/` and `web/`.

### Other programs
| Command | What it does |
|---|---|
| `build\pantrypal_console.exe` | Console version (menu from the Program Flow slide) |
| `build\pantrypal_tests.exe` | Runs the 829 automatic checks |
| `build\pantrypal_server.exe --port 9000` | Use another port (if 8080 is busy, the server also tries 8081, 8082, …) |
| `share.bat` (= `--host 0.0.0.0`) | Let teammates/phones on the same Wi-Fi open the site; the server prints the exact addresses |

### First login (owner account)
The first time the server starts it creates the **owner** account (username `owner`, or `--owner <name>`).
Its first password is printed in the server window and saved in `data/owner_password.txt`; you must choose your
own password at the first login. Delete that file afterwards. Your old pantry/favorites/history files are copied
into the owner's folder (`data/users/owner/`), so nothing is lost.

### Sharing on Wi-Fi
1. Double-click **`share.bat`**. The window lists addresses like `http://192.168.1.23:8080`; teammates open one of them.
2. If Windows Firewall asks, tick **Private networks** and click **Allow**. On a network marked *Public*
   (e.g. campus Wi-Fi), either switch it to Private in Settings → Network → Wi-Fi, or allow the port once
   from an admin PowerShell: `New-NetFirewallRule -DisplayName PantryPal -Direction Inbound -Protocol TCP -LocalPort 8080 -Action Allow`
3. Some campus/guest Wi-Fi blocks devices from talking to each other; then use a phone hotspot instead.

---

## Features

### The five features from our project slides
| Feature | What it does |
|---|---|
| **Ingredient Picker** | Type ingredients or tap them in a categorised list. Typos (`chiken`, `tomatos`), plurals (`green onions`) and Uzbek/Russian names (`tuxum`, `pomidor`, `kartoshka`) are understood. If the text is ambiguous (`tom`), PantryPal asks *"Did you mean…?"*. |
| **Smart Matcher** | Compares all recipes with your pantry. Shows recipes you can cook **now** and recipes **missing only 1–2 ingredients**, sorted ready-first, then by fewest missing. |
| **Step-by-step Cooking** | Each recipe shows the ingredient list (have ✓ / missing ! / basic ~) and numbered steps, **each with a small animated picture** of that action (peeling, slicing, cracking eggs, frying, microwaving...). **Cook Mode** shows one big step at a time with the clip, built-in timers and keyboard arrows. |
| **Save and Load** | Pantry, favorites, shopping list, history, settings and your own recipes are saved to text files in `data/` after every change and loaded again on start. |
| **Student Mode** | Filters by cooking time, diet (any/vegetarian/vegan), how many missing items are allowed, **max extra spend**, and **your equipment** (stove, oven, microwave, kettle). Missing items go to a **shopping list with price estimates**. |

### Accounts, roles and the owner panel
- **Sign up / log in** with your own pantry, favorites, shopping list, history and settings (`data/users/<username>/`).
- **Passwords are never stored.** The C++ server stores a salted **PBKDF2-HMAC-SHA256** hash (20 000 rounds), written
  from scratch in `src/core/Security.cpp` and checked against the official test vectors. Login cookies are random
  256-bit tokens (`HttpOnly`, `SameSite=Lax`); only their SHA-256 is saved. 5 wrong passwords from one network address lock
  that address out of the account for 5 minutes (a stranger cannot lock the real owner out).
- **Sign-up** asks only for a username and a password (typed twice, with a Show button). The **email address**, full
  name and the update-email switch are optional and set on the account page (log in with username *or* email). After
  adding an email, a red dot on the avatar reminds the user to click the **verification link** we email them. Links are signed with
  HMAC-SHA256, expire after 3 days and stop working if the address changes. **Forgot password** emails a one-time reset link.
- **Sign in with Google** (optional): Google's button gives the browser a signed ticket; the C++ server asks Google to
  check it (`src/web/Outbound.cpp`) and only accepts tickets made for our site with a verified email.
- **Newsletter**: the owner (or a moderator with the *send email* right) writes an email on the **Email users** tab of
  the owner panel and sends it to every user with a verified email. Every email has a one-click unsubscribe link.
- **Community recipes** (`#/community`): recipes users share, with 👍 / 👎, star reviews and comments under every recipe.
  The order is decided in C++ (`src/core/Community.cpp`): **For you** = quality (Wilson lower bound of likes, dislikes and
  stars, so 40 likes out of 45 beat 1 out of 1) + a small bonus for discussion + a "new recipe" bonus that fades over about
  two weeks + a bonus for recipes you can already cook from your pantry. Also **Top rated**, **Newest** and **Most discussed**.
  You cannot vote for or review your own recipe, comments are checked (length, characters, one every 15 s) and moderators
  can delete any comment.
- **Three languages**: English (default), Russian and Uzbek, switched with the EN / RU / UZ picker in the header
  (`web/i18n.js`). Ingredients can also be typed in Russian (Cyrillic) and with the curly apostrophes of phone keyboards.
  Recipe names, descriptions, steps, ingredient names and amounts are translated by the C++ server from
  `data/translations_ru.txt` / `data/translations_uz.txt` (`src/core/Translations.cpp`); the English data stays the master
  copy, so matching and the pantry always use the English names. Searching in Russian or Uzbek finds recipes by their translated name.
- **Guests** can browse all recipes, the community page and cook mode without an account.
- **Three roles:** user, moderator, owner. The owner has a **User / Owner switch** in the avatar menu: in user mode the site
  looks exactly like it does for everyone; in owner mode an **Admin panel** link appears and recipes get an **Edit** button.
- **Owner panel** (`#/admin`): overview (users, active this week, top rated, most cooked), **user database** (search, pantry,
  favorites, history of every user, CSV download), change roles, block/unblock, reset a password (temporary password the
  user must change), delete accounts, **edit any recipe** (text, steps, timers, YouTube link), **upload or remove dish photos
  and step videos**, an **announcement banner**, open/close sign-ups, and an **activity log** of every important action.
- **Moderators** get only the rights the owner ticks: edit recipes, upload media, delete user recipes, see users, block users,
  change the banner. Only the owner can change roles, reset passwords, delete accounts and see the activity log.
- **Star ratings** (1-5) on every recipe, shown on cards and in the admin overview.
- **Community recipes:** recipes added by users are shared with everyone and show their author. Authors can edit/delete their own.
- Every rule is enforced in C++ (`src/web/AdminApi.cpp`); the browser only hides buttons.

### Extra features we added
- **Real cooking videos for steps**: 341 of the 385 steps have a short looping overhead clip (`web/media/videos/<recipe-id>/step-<N>.mp4`). The C++ server checks which clip files exist and sends the link with each step; the page plays a clip only while it is on screen. Admins can upload step videos as MP4, WebM, MOV, MKV or WMV; the server recognises the format by its first bytes and converts MOV/MKV/WMV to MP4 with ffmpeg when it is installed (it is in the Docker image).
- **Animated pictures for the other steps**: 69 shaded SVG animations (about 1 MB in total, with gradients, soft shadows and wood grain) drawn from reusable parts (board and knife, pan, pot, bowl, oven, steamer). The C++ program reads each step and picks the matching animation(s). "Peel the potatoes and cut them into sticks" plays a peeling clip, then a potato-cutting clip. A clip is only shown if it fits the recipe's equipment, so a microwave recipe shows a microwave, never a frying pan. Steps with no fitting clip show the dish photo instead of a wrong video.
- **Real photos of every dish** (free-licensed, from Wikimedia Commons), credited on the About page.
- **Expiry dates and "Use soon"**: give pantry items an expiry date. Recipes that use food about to go off are ranked higher and marked 🕒, and the home page warns you. This targets the *less food waste* outcome directly.
- **Shopping list with prices**: rough Tashkent prices per pack, a total, "copy", "print", and **"move bought items to pantry"** in one click.
- **"I cooked this" + My Kitchen stats**: cooking history, meals per day chart, streak, items rescued from expiring, and estimated money saved compared with delivery.
- **Add your own recipe**: a form that the C++ program validates and saves to `data/user_recipes.txt` (shared with everyone).
- **Equipment filter**: dorm students without an oven or stove still get recipes (microwave mug cake, kettle noodles, no-cook salads).
- **78 recipes** (the plan promised 40+); for now **30 are public** and the rest are hidden until their step videos are finished. The owner and moderators can hide or show any recipe from the recipe page or the admin Recipes tab (saved in `recipe_visibility.txt`). They include 33 Uzbek dishes: plov, samsa, lagman, shurpa, manti, dimlama, moshkichiri, mashhurda, chalop, tuxum barak, ko'k somsa, qovoq somsa, qozon kabob, shashlik, shirguruch, katlama, chak-chak, holvaitar, non, nohat sho'rak, xonim, dolma, gumma, ko'k choy and more.
- **YouTube link for each Uzbek dish**: a short, clear video of the whole cooking process ("Watch on YouTube" button).
- **Exact timers**: a step timer can be minutes (`| 5`), seconds (`| 45s`) or `| 1:30`, so "microwave for 45 seconds" really counts 45 seconds.
- **83 ingredients** with English, Uzbek and Russian names. The owner (and moderators allowed to) can add, change and remove ingredients, give them their own emoji, move them between groups and change group emojis on the admin Ingredients tab. `ingredients.txt` stays as shipped: the changes are saved in `ingredient_edits.txt`, `deleted_ingredients.txt` and `ingredient_groups.txt`.
- Surprise me 🎲, favorites, dark mode, mobile layout, print-friendly recipes.

---

## How it is built

```
 Browser (web/)                C++ program (src/)                         Text files (data/)
 ───────────────               ─────────────────────────────────          ──────────────────
 index.html                    web/Http.cpp   our own HTTP server         ingredients.txt
 styles.css     ── HTTP ──▶    web/Api.cpp    /api/... endpoints  ──▶     recipes.txt
 app.js         ◀── JSON ──    web/Json.cpp   JSON writer                 pantry.txt
                                    │                                     favorites.txt
 Console menu ─────────────▶   core/  ◀── same core for both              shopping.txt
 (console/main_console.cpp)     PantryPal   Matcher   Ingredient          history.txt
                                Recipe      UserData  StringUtils         settings.txt
                                                                          user_recipes.txt
```

* **All program logic is C++.** The browser only draws pages and sends clicks; matching, typo correction,
  filtering, prices, validation and saving all happen in `src/core`.
* The web server is written from scratch with sockets (Winsock on Windows, POSIX on Linux/macOS), one thread per
  connection and a mutex so two requests never change the data at the same time. No external libraries.

### Source files
| File | Purpose |
|---|---|
| `src/core/StringUtils.*` | trim, lowercase, split, plural → singular, **Levenshtein edit distance** (typos), dates |
| `src/core/Ingredient.*` | `Ingredient` struct, `IngredientCatalog` (load file, find, **resolve typos**, autocomplete) |
| `src/core/Recipe.*` | `Recipe`, `RecipeIngredient`, `Step` structs, recipe-file parser with error messages, validation, diet detection |
| `src/core/UserData.*` | `Pantry`, `Favorites`, `ShoppingList`, `CookingHistory`, `Settings` with save/load |
| `src/core/Matcher.*` | **Smart Matcher**: evaluate each recipe, Student Mode filters, sorting |
| `src/core/Techniques.*` | Picks the animation(s) for each recipe step from its words, the same sentence and the recipe's equipment |
| `src/core/PantryPal.*` | `PantryPalApp`: owns all data, switches between users' folders, recipe edits, high-level actions (cook, shopping → pantry, stats) |
| `src/core/Security.*` | SHA-256, HMAC, PBKDF2 password hashing and random tokens, written from scratch |
| `src/core/Community.*` | Likes / dislikes, comments and reviews, and the community ranking (Wilson score, freshness, pantry fit) |
| `src/core/Translations.*` | Russian and Uzbek texts for recipes and ingredients, read from `data/translations_*.txt` |
| `src/core/Accounts.*` | Accounts, roles, permissions, login sessions, login lock-out, site settings, activity log |
| `src/web/Http.*` | HTTP request parser, response builder, socket server, static files |
| `src/web/Api.*` | `/api/...` endpoints for pantry, recipes, shopping, ratings |
| `src/web/AdminApi.cpp` | Sign up / log in / user-owner mode and every `/api/admin/...` endpoint |
| `src/web/DataSync.*` | Optional cloud backup of the data folder to a private GitHub repository (for free hosting) |
| `src/web/Outbound.*` | Talks to other websites with `curl`: sends emails (Brevo), checks Google sign-in, keeps Render awake |
| `src/web/Json.*` | Small JSON writer |
| `src/web/main_server.cpp` | Starts the website |
| `src/console/main_console.cpp` | Console menu version |
| `tests/tests.cpp` | 829 automatic checks (own mini test framework) |
| `Dockerfile`, `render.yaml` | Build and run the website on a free cloud server (see "Put it online") |
| `web/` | HTML, CSS, JavaScript (`app.js` pages, `i18n.js` English/Russian/Uzbek texts) and the illustration from our slides |
| `web/media/dishes/` | One real photo per recipe (`<recipe-id>.jpg`) |
| `web/media/videos/` | Step video clips, one folder per recipe (`gumma/step-3.mp4`); steps without a clip use the animation |
| `web/media/steps/` | Step animations (`peel.svg`, `knead.svg`, ...), made by `tools/make_step_animations.js` (Node) |
| `web/media/credits.json` | Author and license of every photo |

---

## Data file formats

All files are plain text, one record per line, so they can be opened and edited in any text editor.
Lines starting with `#` are comments.

**`data/ingredients.txt`**
```
name | category | price UZS | shop unit | staple 1/0 | aliases
tomato | vegetable | 14000 | 1 kg | 0 | tomatoes, pomidor, pamidor
```

**`data/recipes.txt`** (and `user_recipes.txt`)
```
[recipe]
id = tomato-omelette
name = Tomato Omelette
minutes = 10
servings = 1
difficulty = Easy
equipment = stove
ingredient = egg | 2 pcs
optional = cheese | 30 g
step = Heat the oil and fry the tomato until soft. | 3      <- "| 3" = 3-minute timer
[end]
```
If a recipe has a mistake (unknown ingredient, missing `[end]`, a word where a number should be),
it is skipped and the server prints exactly which line is wrong. The rest still load.

**`data/techniques.txt`** (which animation to show for a step)
```
id | animation file | title | action words | object words | equipment shown
cut-potato | cut-potato.svg | Cutting potatoes | cut, slice, dice | potato | any
microwave  | microwave.svg  | Heating food in the microwave | microwave | | microwave
```
A step gets an animation when it contains an action word and one of the object words close to it in the same sentence.
Animations showing a stove, oven, microwave or kettle are only used for recipes that use that equipment.

**User files** (`pantry.txt`, `shopping.txt`, `favorites.txt`, `history.txt`, `settings.txt`) are created automatically.
Delete them to start fresh.

---

## Input checking (no crashes)
* Console: every menu re-asks until the input is a valid number in range; dates must be real dates (`2026-02-30` is rejected); end of input saves and exits cleanly.
* Website: the C++ server checks every value (dates, numbers, diet, equipment, recipe fields, unknown ingredients) and answers with a clear message.
* Accounts: usernames (3-20 of a-z 0-9 _), names, passwords (8+ chars, letter + digit, not the username), roles, stars (1-5), upload types (checked from the file's first bytes) and sizes are all checked in C++.
* Server: malformed requests → 400, not logged in → 401, no permission → 403, uploads over 40 MB (other requests over 1 MB) → 413, `../` paths → 403, POSTs from other websites → 403, more than 64 visitors at once → 503, slow clients time out after 5 s, crashes inside a request → a generic "Server error" (details only in the server log). Tested with 100 parallel requests.
* Email addresses, email subjects and messages (length, characters) and every link in an email (HMAC signature, expiry) are checked in C++.
* Files: bad lines in data files are reported and skipped; bad values in `settings.txt` fall back to safe defaults.

## Tests
`build\pantrypal_tests.exe` runs 829 checks covering string helpers, dates (leap years), typo correction,
recipe parsing (including broken files), recipe save/load round-trip, the matcher and every Student Mode filter,
save/load of all user files, the full cook → shopping → pantry workflow, HTTP parsing, JSON output, path-traversal
protection, step timers in seconds, YouTube link checks, HTTP range requests, the step-animation matcher (including "no frying pan in a microwave recipe"),
and that the shipped `data/` files load with zero errors, every animation file exists and at least 80% of steps get an animation.
The account tests check SHA-256 / HMAC / PBKDF2 against official test vectors, username and password rules, the accounts and
sessions files, login lock-out, moderator permissions, ratings, separate pantries per user, recipe edits that survive a restart,
and the whole website flow (sign up → log in → roles → blocked user → upload type check → logout) through the real `Api` class.
The email tests check address rules, the verification and password-reset links (forged and reused links fail), the
newsletter (permissions, unsubscribe link), Google sign-in with a fake Google answer (a stranger's unverified address is not
handed over), HEAD requests, ETag / 304, Russian and curly-apostrophe ingredient names, and the login lock per network address.

## Put it online (free)
The website runs as a Docker container on **[Render](https://render.com)**'s free plan (no credit card needed).
Free servers forget their files when they restart (after 15 minutes without visitors), so the server can keep its data
(accounts, pantries, edits, uploads) in a **private GitHub repository** and download it again at every start (`src/web/DataSync.cpp`).

1. Push this project to GitHub (private is fine).
2. Create a second, **empty private** repository, e.g. `pantrypal-data`.
3. On GitHub → Settings → Developer settings → **Fine-grained tokens**, create a token for *only* `pantrypal-data`
   with **Contents: Read and write**.
4. On Render: **New → Blueprint**, pick the project repository (it reads `render.yaml`). Fill in:
   * `PANTRYPAL_OWNER_PASSWORD`: the owner's first password (8+ characters, a letter and a digit),
   * `PANTRYPAL_SYNC_REPO`: `https://x-access-token:<token>@github.com/<you>/pantrypal-data.git`.
5. Wait for the build (it compiles the C++ code and runs all tests), then open `https://<name>.onrender.com` and log in as `owner`.
6. **Check that the backup works** (otherwise every pantry is lost at the next restart): log in as owner, switch to Owner
   mode, open the **Admin panel**. The first card says "OK - data last uploaded ..." when it works, or the exact error.
   Then sign up a test user, wait 20 seconds and check that a commit appeared in `pantrypal-data`.

**Emails (optional, free).** Render's free plan blocks normal mail servers, so emails go through
[Brevo](https://www.brevo.com)'s https API (free: 300 emails per day):
1. Create a free Brevo account, add your sender address under *Senders, domains & dedicated IPs → Senders* and confirm it.
2. *SMTP & API → API keys → Generate a new API key*.
3. On Render → Environment add `BREVO_API_KEY` = the key and `MAIL_FROM` = the confirmed sender address.
Without them the site still works and emails are written to `outbox.txt` in the state folder (handy for testing locally).

**Sign in with Google (optional, free).**
1. [Google Cloud Console](https://console.cloud.google.com) → *APIs & Services → OAuth consent screen*: app name PantryPal,
   user type *External*, then *Publish app*.
2. *Credentials → Create credentials → OAuth client ID → Web application*. Fill in **both** lists (otherwise Google shows
   "Error 400: origin_mismatch" or "redirect_uri_mismatch"):
   - **Authorized JavaScript origins**: `https://<name>.onrender.com` and `http://localhost:8080` (no slash at the end)
   - **Authorized redirect URIs**: `https://<name>.onrender.com/api/auth/google/callback` and
     `http://localhost:8080/api/auth/google/callback`
3. On Render → Environment add `GOOGLE_CLIENT_ID` = the client id (`....apps.googleusercontent.com`). The
   "Continue with Google" button appears on the login page by itself. It is our own button: it opens
   `/api/auth/google/start`, Google sends the person back to `/api/auth/google/callback` with a signed ticket, and the C++
   server checks the ticket (and a signed, 10-minute `state` value) before logging anyone in.

**Staying awake.** On Render the server pings its own public address every 10 minutes, so it does not fall asleep and the
first visitor does not wait a minute (one service running all month uses ~744 of the 750 free hours).
Set `PANTRYPAL_KEEP_AWAKE` = `0` to turn this off.

**Troubleshooting (Render → Logs):**
* `ERROR: could not create the owner account ... letter and one digit`: the owner password is too weak (e.g. `iamtheboss`
  has no digit). Change `PANTRYPAL_OWNER_PASSWORD` in Environment; the next start creates the owner.
* Forgot the owner password: in Environment set a new `PANTRYPAL_OWNER_PASSWORD` and add `PANTRYPAL_OWNER_RESET` = `1`,
  deploy once, then **delete** `PANTRYPAL_OWNER_RESET`.
* `cloud backup upload failed ... git says: ...`: the message after "git says" is git's own reason (the token is shown as `***`).
  `403` / `Permission denied` = the token needs **Contents: Read and write** on `pantrypal-data`;
  `Authentication failed` = wrong or expired token; `not found` = wrong repository name in the address.

If the server was asleep anyway (e.g. right after a deploy), the page shows "Waking up the server…" and retries by itself.
Without `PANTRYPAL_SYNC_REPO` the site still works, but accounts and pantries disappear whenever the server restarts.

## Photo credits
Dish photos come from Wikimedia Commons (CC BY / CC BY-SA / public domain). Step animations are drawn for this project. Step video clips were generated with Google Flow (Veo) for this project. YouTube videos are only linked.
Every file, author and license is listed in `web/media/credits.json` and on the website's About page.

---

See [`docs/REPORT.md`](docs/REPORT.md) for the project report draft and [`docs/DEMO_SCRIPT.md`](docs/DEMO_SCRIPT.md) for the Week 14 demo plan.
