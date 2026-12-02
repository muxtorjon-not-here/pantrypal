// tests.cpp - automatic tests for PantryPal (no external library needed).
// Build with build.bat / build.sh and run build/pantrypal_tests.
// Every CHECK prints a line only when it fails; a summary is printed at the end.
#include "../src/core/Accounts.h"
#include "../src/core/Community.h"
#include "../src/core/Ingredient.h"
#include "../src/core/Matcher.h"
#include "../src/core/PantryPal.h"
#include "../src/core/Recipe.h"
#include "../src/core/Security.h"
#include "../src/core/StringUtils.h"
#include "../src/core/Techniques.h"
#include "../src/core/Translations.h"
#include "../src/core/UserData.h"
#include "../src/web/Api.h"
#include "../src/web/DataSync.h"
#include "../src/web/Http.h"
#include "../src/web/Json.h"
#include "../src/web/Outbound.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>

static int passed = 0;
static int failed = 0;
static std::string currentTest;

#define CHECK(condition)                                                                              \
    do {                                                                                              \
        if (condition) {                                                                              \
            passed++;                                                                                 \
        } else {                                                                                      \
            failed++;                                                                                 \
            std::cout << "  FAIL [" << currentTest << "] line " << __LINE__ << ": " #condition "\n"; \
        }                                                                                             \
    } while (0)

#define CHECK_EQ(actual, expected)                                                                   \
    do {                                                                                             \
        auto a_ = (actual);                                                                          \
        auto e_ = (expected);                                                                        \
        if (a_ == e_) {                                                                              \
            passed++;                                                                                \
        } else {                                                                                     \
            failed++;                                                                                \
            std::cout << "  FAIL [" << currentTest << "] line " << __LINE__ << ": " #actual " == "    \
                      << e_ << " but was " << a_ << "\n";                                            \
        }                                                                                            \
    } while (0)

static void test(const std::string& name) { currentTest = name; }

// A small catalog used by several tests.
static IngredientCatalog makeCatalog() {
    IngredientCatalog c;
    c.add({"salt", "staple", 3000, "1 kg", true, {"tuz"}, ""});
    c.add({"vegetable oil", "staple", 22000, "1 l", true, {"oil"}, ""});
    c.add({"egg", "egg", 18000, "10 pcs", false, {"eggs", "tuxum"}, ""});
    c.add({"tomato", "vegetable", 14000, "1 kg", false, {"pomidor"}, ""});
    c.add({"tomato paste", "sauce", 12000, "400 g", false, {}, ""});
    c.add({"onion", "vegetable", 5000, "1 kg", false, {"piyoz"}, ""});
    c.add({"green onion", "vegetable", 2000, "1 bunch", false, {"scallion"}, ""});
    c.add({"chicken", "meat", 45000, "1 kg", false, {"tovuq"}, ""});
    c.add({"cheese", "dairy", 25000, "300 g", false, {}, ""});
    c.add({"chickpeas", "legume", 14000, "1 can", false, {}, ""});
    c.add({"rice", "grain", 16000, "1 kg", false, {"guruch"}, ""});
    return c;
}

static const char* SAMPLE_RECIPES = R"(
[recipe]
id = omelette
name = Omelette
minutes = 10
servings = 1
equipment = stove
ingredient = egg | 2
ingredient = salt | pinch
ingredient = vegetable oil | 1 tbsp
optional = cheese | 30 g
step = Beat eggs.
step = Fry. | 3
[end]

[recipe]
id = tomato-eggs
name = Tomato Eggs
minutes = 15
equipment = stove
ingredient = egg | 2
ingredient = tomato | 1
ingredient = onion | 1
step = Cook everything.
[end]

[recipe]
id = chicken-rice
name = Chicken Rice
minutes = 40
equipment = stove
ingredient = chicken | 200 g
ingredient = rice | 1 cup
ingredient = onion | 1
ingredient = tomato | 1
step = Cook.
[end]

[recipe]
id = chickpea-salad
name = Chickpea Salad
minutes = 5
equipment = none
ingredient = chickpeas | 1 can
ingredient = tomato | 1
step = Mix.
[end]

[recipe]
id = oven-thing
name = Oven Thing
minutes = 5
equipment = oven
ingredient = egg | 1
step = Bake.
[end]
)";

static RecipeBook makeBook(const IngredientCatalog& catalog) {
    RecipeBook book;
    std::istringstream in(SAMPLE_RECIPES);
    book.loadFromStream(in, "sample", catalog, false);
    return book;
}

// ------------------------------------------------------------------

static void testStringUtils() {
    test("strings");
    CHECK_EQ(toLower("HeLLo"), std::string("hello"));
    CHECK_EQ(trim("  hi \t\n"), std::string("hi"));
    CHECK_EQ(trim("   "), std::string(""));
    CHECK_EQ(normalizeName("  Green   ONION! "), std::string("green onion"));
    CHECK_EQ(normalizeName("go'sht"), std::string("go'sht"));
    // Phone keyboards: curly apostrophes (U+02BB, U+2019) and the backtick all mean '
    CHECK_EQ(normalizeName("go\xCA\xBBsht"), std::string("go'sht"));
    CHECK_EQ(normalizeName("go\xE2\x80\x99sht"), std::string("go'sht"));
    CHECK_EQ(normalizeName("go\x60sht"), std::string("go'sht"));
    // Russian capitals become small letters: "ЯЙЦА Ёж" -> "яйца ёж"
    CHECK_EQ(normalizeName("\xD0\xAF\xD0\x99\xD0\xA6\xD0\x90 \xD0\x81\xD0\xB6"),
             std::string("\xD1\x8F\xD0\xB9\xD1\x86\xD0\xB0 \xD1\x91\xD0\xB6"));
    CHECK_EQ(split("a, b ,,c", ',').size(), static_cast<size_t>(3));
    CHECK_EQ(join({"a", "b"}, "+"), std::string("a+b"));
    CHECK_EQ(singularize("tomatoes"), std::string("tomato"));
    CHECK_EQ(singularize("berries"), std::string("berry"));
    CHECK_EQ(singularize("eggs"), std::string("egg"));
    CHECK_EQ(singularize("glass"), std::string("glass"));
    CHECK_EQ(levenshtein("kitten", "sitting"), 3);
    CHECK_EQ(levenshtein("", "abc"), 3);
    CHECK_EQ(levenshtein("same", "same"), 0);
    CHECK_EQ(formatThousands(1234567), std::string("1,234,567"));
    CHECK_EQ(formatThousands(999), std::string("999"));
    CHECK_EQ(formatThousands(0), std::string("0"));

    int n = 0;
    CHECK(parseInt("42", n) && n == 42);
    CHECK(parseInt(" -7 ", n) && n == -7);
    CHECK(!parseInt("12abc", n));
    CHECK(!parseInt("", n));
    CHECK(!parseInt("-", n));
    CHECK(!parseInt("99999999999999", n)); // too big, must not crash
}

static void testDates() {
    test("dates");
    CHECK(isValidDate("2026-02-28"));
    CHECK(isValidDate("2028-02-29"));  // leap year
    CHECK(!isValidDate("2026-02-29")); // not a leap year
    CHECK(!isValidDate("2026-13-01"));
    CHECK(!isValidDate("2026-1-01"));
    CHECK(!isValidDate("hello"));
    CHECK(isValidDate(todayDate()));
    CHECK_EQ(daysBetween("2026-11-18", "2026-11-21"), 3);
    CHECK_EQ(daysBetween("2026-11-21", "2026-11-18"), -3);
    CHECK_EQ(daysBetween("2026-12-31", "2027-01-01"), 1);
    CHECK_EQ(addDays("2026-02-27", 2), std::string("2026-03-01"));
    CHECK_EQ(addDays("2026-01-01", -1), std::string("2025-12-31"));
}

static void testResolver() {
    test("ingredient resolver");
    IngredientCatalog c = makeCatalog();
    CHECK(c.find("Tomato") != nullptr);
    CHECK(c.find("pomidor") != nullptr && c.find("pomidor")->name == "tomato");
    CHECK(c.find("unicorn") == nullptr);

    ResolveResult r = c.resolve("  EGGS ");
    CHECK(r.status == ResolveStatus::Exact && r.match == "egg");

    r = c.resolve("tomatoes"); // plural rule
    CHECK(r.status == ResolveStatus::Exact && r.match == "tomato");

    r = c.resolve("green onions"); // plural of the last word only
    CHECK(r.status == ResolveStatus::Exact && r.match == "green onion");

    r = c.resolve("chiken"); // typo
    CHECK(r.status == ResolveStatus::Corrected && r.match == "chicken");

    r = c.resolve("tuxum"); // Uzbek alias
    CHECK(r.status == ResolveStatus::Exact && r.match == "egg");

    r = c.resolve("tom"); // ambiguous prefix -> suggestions
    CHECK(r.status == ResolveStatus::Suggestions);
    CHECK(r.suggestions.size() >= 2);

    r = c.resolve("xyzxyzxyz");
    CHECK(r.status == ResolveStatus::Unknown);

    r = c.resolve("   ");
    CHECK(r.status == ResolveStatus::Empty);

    CHECK(!c.add({"egg", "egg", 1, "", false, {}, ""})); // duplicate rejected
    CHECK(!c.autocomplete("to", 5).empty());
    CHECK_EQ(c.autocomplete("to", 5)[0], std::string("tomato"));
}

static void testCatalogFile() {
    test("catalog file");
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_catalog";
    std::filesystem::create_directories(dir);
    std::string path = (dir / "ingredients.txt").string();
    {
        std::ofstream f(path);
        f << "# comment\n";
        f << "egg | egg | 18000 | 10 pcs | 0 | eggs\n";
        f << "broken line without bars\n";
        f << "milk | dairy | notanumber | 1 l | 0 |\n";
        f << "salt | staple | 3000 | 1 kg | 1\n";
    }
    IngredientCatalog c;
    CHECK(c.loadFromFile(path));
    CHECK_EQ(c.all().size(), static_cast<size_t>(2));
    CHECK_EQ(c.errors().size(), static_cast<size_t>(2)); // the two bad lines are reported, not crashing
    CHECK(c.find("salt") != nullptr && c.find("salt")->staple);

    IngredientCatalog missing;
    CHECK(!missing.loadFromFile((dir / "does_not_exist.txt").string()));
    std::filesystem::remove_all(dir);
}

static void testRecipeParsing() {
    test("recipe parsing");
    IngredientCatalog c = makeCatalog();
    RecipeBook book = makeBook(c);
    CHECK_EQ(book.all().size(), static_cast<size_t>(5));
    CHECK(book.errors().empty());

    const Recipe* omelette = book.find("omelette");
    CHECK(omelette != nullptr);
    CHECK_EQ(omelette->ingredients.size(), static_cast<size_t>(4));
    CHECK(omelette->ingredients[3].optional);
    CHECK_EQ(omelette->steps[1].timerSeconds, 180);
    CHECK_EQ(dietOf(*omelette, c), std::string("vegetarian")); // optional cheese ignored, egg counts
    CHECK_EQ(dietOf(*book.find("chicken-rice"), c), std::string("meat"));
    CHECK_EQ(dietOf(*book.find("chickpea-salad"), c), std::string("vegan"));

    // Broken recipes are skipped with clear messages, valid ones still load.
    std::istringstream bad(
        "[recipe]\nid = a\nname = Bad\nminutes = ten\ningredient = egg\nstep = x\n[end]\n"
        "[recipe]\nid = b\nname = Unknown food\nminutes = 5\ningredient = dragon fruit\nstep = x\n[end]\n"
        "[recipe]\nid = c\nname = No steps\nminutes = 5\ningredient = egg\n[end]\n"
        "[recipe]\nid = omelette\nname = Duplicate\nminutes = 5\ningredient = egg\nstep = x\n[end]\n"
        "[recipe]\nid = ok\nname = Fine\nminutes = 5\ningredient = eggs\nstep = x\n[end]\n"
        "[recipe]\nid = open\nname = Never closed\n");
    book.loadFromStream(bad, "bad", c, false);
    CHECK_EQ(book.all().size(), static_cast<size_t>(6)); // only "ok" was added
    CHECK(book.find("ok") != nullptr && book.find("ok")->ingredients[0].name == "egg"); // alias accepted
    CHECK(book.errors().size() >= 5);
}

// Step timers can be written in minutes ("5"), seconds ("45s") or m:ss ("1:30"),
// so a step that says "45 seconds" gets a 45 second timer, not a whole minute.
static void testHiddenKey() {
    test("recipe 'hidden' key");
    IngredientCatalog catalog = makeCatalog();
    RecipeBook book;
    std::istringstream in("[recipe]\nid = h\nname = H\nminutes = 5\nservings = 1\nhidden = yes\ningredient = egg | 1\nstep = Boil the egg. | 5\n[end]\n");
    book.loadFromStream(in, "hidden", catalog, false);
    CHECK(book.errors().empty());
    CHECK(book.find("h") != nullptr && book.find("h")->hidden);
    CHECK(book.setHidden("h", false));
    CHECK(!book.find("h")->hidden);
    CHECK(!book.setHidden("nope", true));
}

static void testTimersAndVideoLinks() {
    test("step timers and video links");
    int s = -1;
    CHECK(parseTimer("5", s) && s == 300);
    CHECK(parseTimer("45s", s) && s == 45);
    CHECK(parseTimer(" 90S ", s) && s == 90);
    CHECK(parseTimer("1:30", s) && s == 90);
    CHECK(!parseTimer("", s));
    CHECK(!parseTimer("abc", s));
    CHECK(!parseTimer("1:75", s));
    CHECK(!parseTimer("-5", s));
    CHECK_EQ(formatTimer(300), std::string("5"));
    CHECK_EQ(formatTimer(45), std::string("45s"));
    CHECK_EQ(formatTimer(90), std::string("1:30"));
    CHECK(isYoutubeUrl("https://www.youtube.com/watch?v=OeA39PDtU4k"));
    CHECK(isYoutubeUrl("https://youtu.be/OeA39PDtU4k"));
    CHECK(!isYoutubeUrl("https://www.youtube.com/watch?v="));
    CHECK(!isYoutubeUrl("http://evil.example/watch?v=1"));
    CHECK(!isYoutubeUrl("https://youtu.be/x\"onload=alert(1)"));
}

static void testRecipeRoundTrip() {
    test("recipe save/load");
    IngredientCatalog c = makeCatalog();
    RecipeBook book = makeBook(c);
    Recipe mine;
    mine.id = makeRecipeId("My Best Rice!");
    CHECK_EQ(mine.id, std::string("my-best-rice"));
    mine.name = "My Best Rice | special";
    mine.minutes = 20;
    mine.userCreated = true;
    mine.equipment = {"stove"};
    mine.ingredients = {{"rice", "1 cup", false}, {"onion", "1", true}};
    mine.steps = {{"Boil the rice", 900}, {"Eat\nit", 45}}; // timers are in seconds
    mine.videoUrl = "https://youtu.be/OeA39PDtU4k";
    CHECK(book.add(mine, c).empty());

    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_recipes";
    std::filesystem::create_directories(dir);
    std::string path = (dir / "user_recipes.txt").string();
    CHECK(book.saveUserRecipes(path));

    RecipeBook loaded;
    CHECK(loaded.loadFromFile(path, c, true));
    CHECK_EQ(loaded.all().size(), static_cast<size_t>(1));
    const Recipe* r = loaded.find("my-best-rice");
    CHECK(r != nullptr && r->userCreated && r->steps[0].timerSeconds == 900 && r->ingredients[1].optional);
    CHECK(r != nullptr && r->steps[1].timerSeconds == 45 && r->videoUrl == "https://youtu.be/OeA39PDtU4k");
    CHECK(r != nullptr && r->name == "My Best Rice / special"); // separator removed safely

    CHECK(!book.removeUserRecipe("omelette")); // built-in recipes are protected
    CHECK(book.removeUserRecipe("my-best-rice"));
    std::filesystem::remove_all(dir);
}

static void testMatcher() {
    test("smart matcher");
    IngredientCatalog c = makeCatalog();
    RecipeBook book = makeBook(c);
    Pantry pantry;
    std::string today = "2026-11-18";
    pantry.add("egg", "", today);
    pantry.add("tomato", "2026-11-19", today); // expires tomorrow

    MatchQuery q;
    q.filters.equipment = {"stove"};
    std::vector<MatchResult> results = findRecipes(book, pantry, c, q, today);

    // omelette: egg + staples -> ready. tomato-eggs: missing onion (1). chickpea-salad: missing chickpeas (1).
    // chicken-rice: missing chicken, rice, onion (3) -> skipped. oven-thing: no oven -> skipped.
    CHECK_EQ(results.size(), static_cast<size_t>(3));
    CHECK_EQ(results[0].recipe->id, std::string("omelette"));
    CHECK(results[0].missing.empty());
    CHECK_EQ(results[0].percent, 100);
    // Both others miss one item, but tomato-eggs/chickpea-salad both use the expiring tomato,
    // so the next tie-breakers decide: higher percent first (tomato-eggs 2/3=66 vs chickpea 1/2=50).
    CHECK_EQ(results[1].recipe->id, std::string("tomato-eggs"));
    CHECK_EQ(results[1].expiringUsed, 1);
    CHECK_EQ(results[1].missingCost, 5000);

    // Without "assume basics", the omelette needs salt and oil.
    q.filters.assumeStaples = false;
    results = findRecipes(book, pantry, c, q, today);
    CHECK(results[0].recipe->id != "omelette" || !results[0].missing.empty());
    q.filters.assumeStaples = true;

    // Ready only
    q.filters.maxMissing = 0;
    CHECK_EQ(findRecipes(book, pantry, c, q, today).size(), static_cast<size_t>(1));

    // Diet filter: vegan only keeps the chickpea salad.
    q.filters.maxMissing = 2;
    q.filters.diet = "vegan";
    results = findRecipes(book, pantry, c, q, today);
    CHECK_EQ(results.size(), static_cast<size_t>(1));
    CHECK_EQ(results[0].recipe->id, std::string("chickpea-salad"));

    // Time filter
    q.filters.diet = "any";
    q.filters.maxMinutes = 8;
    CHECK_EQ(findRecipes(book, pantry, c, q, today).size(), static_cast<size_t>(1)); // chickpea salad, 5 min

    // Budget filter: max 6000 so'm extra -> chickpeas (14000) are too expensive.
    q.filters.maxMinutes = 0;
    q.filters.maxBudget = 6000;
    results = findRecipes(book, pantry, c, q, today);
    CHECK_EQ(results.size(), static_cast<size_t>(2));

    // Equipment: with an oven the oven recipe appears (it only needs egg).
    q.filters.maxBudget = 0;
    q.filters.equipment = {"stove", "oven"};
    CHECK_EQ(findRecipes(book, pantry, c, q, today).size(), static_cast<size_t>(4));

    // Browse mode ignores the missing limit; search narrows down.
    q.browseAll = true;
    CHECK_EQ(findRecipes(book, pantry, c, q, today).size(), static_cast<size_t>(5));
    q.search = "rice";
    CHECK_EQ(findRecipes(book, pantry, c, q, today).size(), static_cast<size_t>(1));
}

static void testUserDataFiles() {
    test("user data files");
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_userdata";
    std::filesystem::create_directories(dir);
    std::string d = dir.string() + "/";

    Pantry p;
    CHECK(p.add("egg", "2026-11-20", "2026-11-18"));
    CHECK(!p.add("egg", "2026-11-25", "2026-11-18")); // duplicate updates expiry
    CHECK_EQ(p.get("egg")->expiry, std::string("2026-11-25"));
    p.add("rice", "", "2026-11-18");
    CHECK(p.save(d + "pantry.txt"));
    Pantry p2;
    CHECK(p2.load(d + "pantry.txt"));
    CHECK_EQ(p2.size(), static_cast<size_t>(2));
    CHECK(p2.has("rice"));
    CHECK_EQ(p2.expiringWithin(3, "2026-11-23").size(), static_cast<size_t>(1));
    CHECK(p2.remove("egg") && !p2.remove("egg"));

    Favorites f;
    CHECK(f.toggle("a"));
    CHECK(!f.toggle("a"));
    f.toggle("b");
    CHECK(f.save(d + "fav.txt"));
    Favorites f2;
    CHECK(f2.load(d + "fav.txt") && f2.contains("b") && !f2.contains("a"));

    ShoppingList s;
    CHECK(s.add("egg", "Omelette"));
    CHECK(!s.add("egg", "")); // no duplicates
    s.add("milk", "");
    s.toggle("milk");
    CHECK(s.save(d + "shop.txt"));
    ShoppingList s2;
    CHECK(s2.load(d + "shop.txt"));
    CHECK_EQ(s2.items().size(), static_cast<size_t>(2));
    CHECK(s2.items()[1].checked && s2.items()[0].forRecipe == "Omelette");
    CHECK_EQ(s2.clearChecked(), 1);

    Settings st;
    st.diet = "vegan";
    st.maxMinutes = 20;
    st.equipment = {"kettle"};
    CHECK(st.save(d + "settings.txt"));
    Settings st2;
    CHECK(st2.load(d + "settings.txt"));
    CHECK(st2.diet == "vegan" && st2.maxMinutes == 20 && st2.hasEquipment("kettle") && !st2.hasEquipment("stove"));
    CHECK(st2.hasEquipment("none"));

    // A hand-edited settings file with bad values keeps the safe defaults.
    {
        std::ofstream bad(d + "bad_settings.txt");
        bad << "maxMissing = 99\ndiet = carnivore\nmaxMinutes = abc\n";
    }
    Settings st3;
    CHECK(st3.load(d + "bad_settings.txt"));
    CHECK(st3.maxMissing == 2 && st3.diet == "any" && st3.maxMinutes == 0);

    CHECK(!p.load(d + "missing_file.txt")); // missing files are reported, not a crash
    std::filesystem::remove_all(dir);
}

static void testAppWorkflow() {
    test("app workflow");
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_app";
    std::filesystem::create_directories(dir);
    {
        std::ofstream ing(dir / "ingredients.txt");
        ing << "salt | staple | 3000 | 1 kg | 1 |\n"
               "egg | egg | 18000 | 10 pcs | 0 | eggs\n"
               "tomato | vegetable | 14000 | 1 kg | 0 |\n"
               "onion | vegetable | 5000 | 1 kg | 0 |\n";
        std::ofstream rec(dir / "recipes.txt");
        rec << "[recipe]\nid = te\nname = Tomato Eggs\nminutes = 10\nequipment = stove\n"
               "ingredient = egg | 2\ningredient = tomato | 1\ningredient = onion | 1\ningredient = salt | pinch\n"
               "step = Cook.\n[end]\n";
    }
    PantryPalApp app(dir.string());
    app.setTodayForTesting("2026-11-18");
    std::vector<std::string> messages;
    CHECK(app.load(messages));
    CHECK(messages.empty());

    app.pantry.add("egg", "2026-11-19", app.today());
    app.pantry.add("tomato", "", app.today());
    const Recipe* recipe = app.recipes.find("te");
    CHECK(recipe != nullptr);
    CHECK_EQ(app.addMissingToShopping(*recipe), 1); // onion
    CHECK_EQ(app.addMissingToShopping(*recipe), 0); // not added twice
    CHECK_EQ(app.shoppingTotal(false), 5000LL);

    app.shopping.toggle("onion");
    CHECK_EQ(app.moveCheckedToPantry(), 1);
    CHECK(app.pantry.has("onion"));
    CHECK(app.shopping.items().empty());

    CookedEntry entry = app.markCooked(*recipe, true);
    CHECK_EQ(entry.rescued, 1);       // the egg was about to expire
    CHECK(!app.pantry.has("egg"));     // used up
    CHECK_EQ(app.pantry.size(), static_cast<size_t>(0));

    CookingStats s = app.stats();
    CHECK_EQ(s.totalCooked, 1);
    CHECK_EQ(s.streakDays, 1);
    CHECK_EQ(s.last7Days[6], 1);
    CHECK_EQ(s.estimatedSavings, static_cast<long long>(SAVING_PER_HOME_MEAL_UZS));

    // Save everything, load into a fresh app and compare: data survives a restart.
    app.favorites.toggle("te");
    CHECK(app.saveAll());
    PantryPalApp again(dir.string());
    again.setTodayForTesting("2026-11-18");
    std::vector<std::string> m2;
    CHECK(again.load(m2));
    CHECK(again.favorites.contains("te"));
    CHECK_EQ(again.history.entries().size(), static_cast<size_t>(1));
    std::filesystem::remove_all(dir);
}

static void testHttpAndJson() {
    test("http + json");
    CHECK_EQ(urlDecode("green+onion%21"), std::string("green onion!"));
    CHECK_EQ(urlDecode("100%"), std::string("100%")); // broken escape left as it is
    std::map<std::string, std::string> form = parseUrlEncoded("name=egg&expiry=2026-11-20&flag");
    CHECK_EQ(form["name"], std::string("egg"));
    CHECK_EQ(form["expiry"], std::string("2026-11-20"));
    CHECK(form.count("flag") == 1);

    HttpRequest req;
    std::string raw =
        "POST /api/pantry/add?x=1 HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/x-www-form-urlencoded\r\n"
        "Content-Length: 8\r\n\r\nname=egg";
    CHECK(parseHttpRequest(raw, req));
    CHECK_EQ(req.method, std::string("POST"));
    CHECK_EQ(req.path, std::string("/api/pantry/add"));
    CHECK_EQ(req.param("name"), std::string("egg"));
    CHECK_EQ(req.param("x"), std::string("1"));
    CHECK_EQ(req.headers["host"], std::string("localhost"));

    HttpRequest bad;
    CHECK(!parseHttpRequest("garbage", bad));
    CHECK(!parseHttpRequest("GET nopath HTTP/1.1\r\n\r\n", bad));

    HttpResponse res;
    res.body = "hi";
    std::string built = buildResponse(res);
    CHECK(startsWith(built, "HTTP/1.1 200 OK\r\n"));
    CHECK(built.find("Content-Length: 2") != std::string::npos);
    CHECK_EQ(mimeTypeFor("/app.js"), std::string("application/javascript; charset=utf-8"));

    // Range requests (used by video players)
    std::filesystem::path webDir = std::filesystem::temp_directory_path() / "pantrypal_test_web";
    std::filesystem::create_directories(webDir / "media");
    { std::ofstream f(webDir / "media" / "clip.mp4", std::ios::binary); f << "0123456789"; }
    HttpResponse part = serveStaticFile(webDir.string(), "/media/clip.mp4", "bytes=2-5");
    CHECK_EQ(part.status, 206);
    CHECK_EQ(part.body, std::string("2345"));
    CHECK_EQ(part.headers["Content-Range"], std::string("bytes 2-5/10"));
    CHECK_EQ(serveStaticFile(webDir.string(), "/media/clip.mp4", "bytes=7-").body, std::string("789"));
    CHECK_EQ(serveStaticFile(webDir.string(), "/media/clip.mp4", "bytes=-3").body, std::string("789"));
    CHECK_EQ(serveStaticFile(webDir.string(), "/media/clip.mp4", "bytes=20-").status, 416);
    CHECK_EQ(serveStaticFile(webDir.string(), "/media/clip.mp4", "").body.size(), static_cast<size_t>(10));
    CHECK_EQ(mimeTypeFor("/x.mp4"), std::string("video/mp4"));
    CHECK_EQ(mimeTypeFor("/x.webm"), std::string("video/webm"));
    CHECK_EQ(mimeTypeFor("/x.MOV"), std::string("video/quicktime"));
    std::filesystem::remove_all(webDir);

    // Uploaded media is recognised by its first bytes, not by its name
    auto bytes = [](const std::string& head) { return head + std::string(64, '\0'); };
    CHECK_EQ(detectMediaType(bytes(std::string("\0\0\0\x18" "ftypisom", 12))), std::string("mp4"));
    CHECK_EQ(detectMediaType(bytes(std::string("\0\0\0\x14" "ftypqt  ", 12))), std::string("mov"));
    CHECK_EQ(detectMediaType(bytes(std::string("\0\0\0\x08" "wide", 8))), std::string("mov"));
    CHECK_EQ(detectMediaType(bytes("\x1A\x45\xDF\xA3\x9F\x42\x82\x84webm")), std::string("webm"));
    CHECK_EQ(detectMediaType(bytes("\x1A\x45\xDF\xA3\x9F\x42\x82\x88matroska")), std::string("mkv"));
    CHECK_EQ(detectMediaType(bytes("\x30\x26\xB2\x75\x8E\x66\xCF\x11")), std::string("wmv"));
    CHECK_EQ(detectMediaType(bytes("MZ\x90")), std::string("")); // a renamed .exe
    CHECK_EQ(detectMediaType("\x1A\x45"), std::string(""));      // too short to tell

    HttpResponse traversal = serveStaticFile("web", "/../data/pantry.txt");
    CHECK_EQ(traversal.status, 403);

    JsonWriter j;
    j.beginObject().key("a").value(1).key("b").beginArray().value("x\"y").value(true).endArray().key("c").null().endObject();
    CHECK_EQ(j.str(), std::string("{\"a\":1,\"b\":[\"x\\\"y\",true],\"c\":null}"));
    CHECK_EQ(jsonEscape("line\nbreak"), std::string("line\\nbreak"));
}


static void testTechniques() {
    test("step videos");
    CHECK_EQ(findWord("slice the onions", "onion"), static_cast<size_t>(10));
    CHECK_EQ(findWord("chopped dill", "chop"), static_cast<size_t>(0));
    CHECK(findWord("fry the eggplant", "egg") == std::string::npos); // "eggplant" is not "egg"
    CHECK(findWord("unpeeled", "peel") == std::string::npos);        // must start a word

    TechniqueLibrary lib;
    lib.add({"peel", "peel.mp4", "Peeling", {"peel"}, {}});
    lib.add({"cut-potato", "cut-potato.mp4", "Cutting potatoes", {"cut", "slice"}, {"potato"}});
    lib.add({"chop-onion", "chop-onion.mp4", "Chopping an onion", {"cut", "slice", "chop"}, {"onion"}});
    lib.add({"fry-egg", "fry-egg.mp4", "Frying an egg", {"fry"}, {"egg"}});
    lib.add({"stir", "stir.mp4", "Stirring", {"stir"}, {}});

    // The example from our users: two clips, in the order of the text.
    std::vector<const Technique*> v = lib.forStep("Peel the potatoes and cut them into thin sticks.");
    CHECK_EQ(v.size(), static_cast<size_t>(2));
    CHECK(v.size() == 2 && v[0]->id == "peel" && v[1]->id == "cut-potato");

    // The object closest to the action word wins.
    v = lib.forStep("Slice the onion, then put it next to the potatoes.");
    CHECK(!v.empty() && v[0]->id == "chop-onion");

    // Word endings must be real words: eggplant is not egg.
    CHECK(lib.forStep("Fry the eggplant until soft.").empty());
    CHECK(!lib.forStep("Fry the eggs.").empty());

    // A general technique can be the first clip but never an extra one.
    v = lib.forStep("Slice the onion and stir.");
    CHECK_EQ(v.size(), static_cast<size_t>(1));
    CHECK(lib.forStep("Serve with honey.").empty());

    // Equipment: a microwave recipe never shows a frying pan, it shows the microwave instead.
    Technique pan{"omelette", "omelette.mp4", "Omelette in a pan", {"just set"}, {}};
    pan.equipment = "stove";
    Technique micro{"microwave", "microwave.mp4", "Microwave", {"microwave"}, {}};
    micro.equipment = "microwave";
    lib.add(pan);
    lib.add(micro);
    std::string step = "Microwave again until just set.";
    v = lib.forStep(step, {"microwave"});
    CHECK(v.size() == 1 && v[0]->id == "microwave");
    v = lib.forStep("Cook until just set.", {"microwave"});
    CHECK(v.empty());                                  // better no clip than a wrong clip
    CHECK(!lib.forStep("Cook until just set.", {"stove"}).empty());
    CHECK_EQ(lib.forStep("Peel, cut the potato, slice the onion.", {}, 3).size(), static_cast<size_t>(3));
}

static void testRealDataFiles() {
    test("real data files");
    // Checks the shipped data folder: every recipe must load without errors.
    std::string dataDir;
    for (const std::string& candidate : std::vector<std::string>{"data", "../data", "../../data"}) {
        std::ifstream probe(candidate + "/recipes.txt");
        if (probe.is_open()) {
            dataDir = candidate;
            break;
        }
    }
    if (dataDir.empty()) {
        std::cout << "  (skipped: run the tests from the project folder to check data/)\n";
        return;
    }
    IngredientCatalog catalog;
    CHECK(catalog.loadFromFile(dataDir + "/ingredients.txt"));
    CHECK(catalog.errors().empty());
    for (const std::string& e : catalog.errors()) std::cout << "    " << e << "\n";
    // Russian (Cyrillic) names and Uzbek words with a phone apostrophe are understood.
    CHECK_EQ(catalog.resolve("\xD0\x9F\xD0\xBE\xD0\xBC\xD0\xB8\xD0\xB4\xD0\xBE\xD1\x80\xD1\x8B").match, std::string("tomato")); // Помидоры
    CHECK_EQ(catalog.resolve("go\xCA\xBBsht").match, std::string("beef"));
    RecipeBook book;
    CHECK(book.loadFromFile(dataDir + "/recipes.txt", catalog, false));
    CHECK(book.errors().empty());
    for (const std::string& e : book.errors()) std::cout << "    " << e << "\n";
    CHECK(book.all().size() >= 40); // promised "40+ recipes" in the project plan
    int publicRecipes = 0;
    for (const Recipe& r : book.all()) {
        if (!r.hidden) publicRecipes++;
    }
    CHECK_EQ(publicRecipes, 30); // the best 30 are public; the others wait (hidden) until their videos are ready

    // No alias may point to two different ingredients.
    std::map<std::string, std::string> owner;
    bool unique = true;
    for (const Ingredient& ingredient : catalog.all()) {
        std::vector<std::string> names = ingredient.aliases;
        names.push_back(ingredient.name);
        for (const std::string& n : names) {
            if (owner.count(n) && owner[n] != ingredient.name) {
                unique = false;
                std::cout << "    alias '" << n << "' used by " << owner[n] << " and " << ingredient.name << "\n";
            }
            owner[n] = ingredient.name;
        }
    }
    CHECK(unique);

    TechniqueLibrary techniques;
    CHECK(techniques.loadFromFile(dataDir + "/techniques.txt"));
    CHECK(techniques.errors().empty());
    CHECK(techniques.all().size() >= 40);
    int missingAnimations = 0;
    for (const Technique& t : techniques.all()) {
        std::ifstream clip(dataDir + "/../web/media/steps/" + t.animationFile, std::ios::binary);
        if (!clip.is_open()) {
            missingAnimations++;
            std::cout << "    missing animation " << t.animationFile << '\n';
        }
    }
    CHECK_EQ(missingAnimations, 0);
    // Most recipe steps should get an animation.
    int steps = 0, withVideo = 0;
    for (const Recipe& r : book.all()) {
        for (const Step& s : r.steps) {
            steps++;
            if (!techniques.forStep(s.text, r.equipment).empty()) withVideo++;
        }
    }
    CHECK(withVideo * 100 >= steps * 80);

    // No stove animation may ever appear in a recipe that does not use a stove.
    int wrongEquipment = 0;
    for (const Recipe& r : book.all()) {
        for (const Step& s : r.steps) {
            for (const Technique* t : techniques.forStep(s.text, r.equipment)) {
                if (t->equipment != "any" &&
                    std::find(r.equipment.begin(), r.equipment.end(), t->equipment) == r.equipment.end()) {
                    wrongEquipment++;
                }
            }
        }
    }
    CHECK_EQ(wrongEquipment, 0);
}

// ======================= accounts, security and the website API =======================

static void testSecurity() {
    test("sha256 / hmac / pbkdf2");
    // Official test vectors (FIPS 180-4, RFC 4231, RFC 7914).
    CHECK_EQ(toHex(sha256("")), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    CHECK_EQ(toHex(sha256("abc")), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK_EQ(toHex(sha256(std::string(1000, 'a'))).size(), static_cast<size_t>(64)); // several blocks
    CHECK_EQ(toHex(hmacSha256("Jefe", "what do ya want for nothing?")),
             std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
    CHECK_EQ(pbkdf2Sha256Hex("passwd", "salt", 1),
             std::string("55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"));
    CHECK_EQ(pbkdf2Sha256Hex("Password", "NaCl", 80000),
             std::string("4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56"));

    std::string a = randomHex(16), b = randomHex(16);
    CHECK_EQ(a.size(), static_cast<size_t>(32));
    CHECK(a != b);
    CHECK(a.find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(constantTimeEquals("abc", "abc"));
    CHECK(!constantTimeEquals("abc", "abd"));
    CHECK(!constantTimeEquals("abc", "abcd"));
}

static void testAccountRules() {
    test("account validation");
    CHECK(!checkUsername("ab").empty());
    CHECK(!checkUsername("a b c").empty());
    CHECK(!checkUsername("1abc").empty());       // must start with a letter
    CHECK(!checkUsername("../etc").empty());     // becomes a folder name, so no path tricks
    CHECK(checkUsername("ali_99").empty());
    CHECK_EQ(normalizeUsername("  Ali "), std::string("ali"));
    CHECK(!checkPassword("abc1", "ali").empty());       // too short
    CHECK(!checkPassword("abcdefgh", "ali").empty());   // no digit
    CHECK(!checkPassword("12345678", "ali").empty());   // no letter
    CHECK(!checkPassword("myali2024", "ali").empty());  // contains the username
    CHECK(checkPassword("tomato2026", "ali").empty());
    CHECK(!checkDisplayName("").empty());
    CHECK(!checkDisplayName("a|b").empty());
    CHECK(checkDisplayName("Ali Valiyev").empty());

    Role role;
    CHECK(parseRole("Moderator", role) && role == Role::Moderator);
    CHECK(!parseRole("king", role));
    CHECK_EQ(roleName(Role::Owner), std::string("owner"));
}

static void testAccountStore() {
    test("account store");
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_accounts";
    std::filesystem::create_directories(dir);
    std::string path = (dir / "accounts.txt").string();

    AccountStore store;
    store.setHashRoundsForTesting(3);
    CHECK(store.create("Ali", "Ali V.", "tomato2026", Role::User, "2026-11-19").empty());
    CHECK(!store.create("ali", "Other", "tomato2026", Role::User, "2026-11-19").empty()); // taken
    CHECK(store.create("boss", "Boss", "secret123", Role::Owner, "2026-11-19").empty());
    CHECK(!store.create("boss2", "Boss 2", "secret123", Role::Owner, "2026-11-19").empty()); // one owner only
    const Account* ali = store.find("ALI");
    CHECK(ali != nullptr);
    CHECK(ali->passwordHash.find("tomato2026") == std::string::npos); // never stored in plain text
    CHECK(store.verifyPassword(*ali, "tomato2026"));
    CHECK(!store.verifyPassword(*ali, "tomato2027"));
    CHECK(store.owner() != nullptr && store.owner()->username == "boss");

    store.find("ali")->banned = true;
    CHECK(store.save(path));
    { std::ofstream add(path, std::ios::app); add << "broken line without fields\n"; }
    AccountStore loaded;
    CHECK(loaded.load(path));
    CHECK_EQ(loaded.all().size(), static_cast<size_t>(2));
    CHECK(loaded.find("ali")->banned);
    CHECK(loaded.verifyPassword(*loaded.find("ali"), "tomato2026")); // the rounds are stored with the hash
    CHECK(loaded.remove("ali"));
    CHECK(loaded.find("ali") == nullptr);
    std::filesystem::remove_all(dir);
}

static void testSessionsAndPermissions() {
    test("sessions + login guard + permissions");
    SessionStore sessions;
    std::string token = sessions.create("ali", 1000, 60);
    CHECK_EQ(token.size(), static_cast<size_t>(64));
    CHECK(sessions.find(token, 1010) != nullptr);
    CHECK(sessions.find(token + "x", 1010) == nullptr);
    CHECK(sessions.find(std::string(64, '0'), 1010) == nullptr);
    CHECK(sessions.find(token, 1061) == nullptr); // expired
    std::string t2 = sessions.create("ali", 1000, 60);
    std::string t3 = sessions.create("bob", 1000, 60);
    sessions.find(t3, 1001)->staffMode = true;
    sessions.removeUser("ali");
    CHECK(sessions.find(t2, 1001) == nullptr);
    std::filesystem::path file = std::filesystem::temp_directory_path() / "pantrypal_test_sessions.txt";
    CHECK(sessions.save(file.string()));
    SessionStore loaded;
    CHECK(loaded.load(file.string()));
    CHECK(loaded.find(t3, 1001) != nullptr && loaded.find(t3, 1001)->staffMode);
    std::ifstream raw(file);
    std::string content((std::istreambuf_iterator<char>(raw)), std::istreambuf_iterator<char>());
    CHECK(content.find(t3) == std::string::npos); // only the hash of the token is saved
    raw.close();
    std::filesystem::remove(file);

    LoginGuard guard;
    for (int i = 0; i < MAX_LOGIN_FAILURES - 1; i++) guard.recordFailure("ali", 100);
    CHECK_EQ(guard.lockedFor("ali", 100), 0LL);
    guard.recordFailure("ali", 100);
    CHECK(guard.lockedFor("Ali", 101) > 0);
    CHECK_EQ(guard.lockedFor("ali", 100 + LOGIN_LOCK_SECONDS), 0LL);
    guard.recordSuccess("ali");
    CHECK_EQ(guard.lockedFor("ali", 101), 0LL);

    SiteSettings site;
    Account owner, mod, user;
    owner.role = Role::Owner;
    mod.role = Role::Moderator;
    CHECK(hasPermission(owner, site, Perm::EditMedia));
    CHECK(hasPermission(mod, site, Perm::EditRecipes));
    CHECK(!hasPermission(mod, site, Perm::EditMedia)); // not given to moderators by default
    CHECK(!hasPermission(user, site, Perm::ViewUsers));
    site.moderatorPermissions = {Perm::EditMedia};
    CHECK(hasPermission(mod, site, Perm::EditMedia));
    CHECK(!hasPermission(mod, site, Perm::EditRecipes));
    mod.banned = true;
    CHECK(!hasPermission(mod, site, Perm::EditMedia));
    CHECK_EQ(permissionsOf(owner, site).size(), allPermissions().size());

    site.announcement = "Plov day on Friday!";
    site.signupsOpen = false;
    std::filesystem::path siteFile = std::filesystem::temp_directory_path() / "pantrypal_test_site.txt";
    CHECK(site.save(siteFile.string()));
    SiteSettings site2;
    CHECK(site2.load(siteFile.string()));
    CHECK_EQ(site2.announcement, site.announcement);
    CHECK(!site2.signupsOpen);
    CHECK(site2.moderatorPermissions == site.moderatorPermissions);
    std::filesystem::remove(siteFile);
}

static void testRatings() {
    test("ratings");
    RatingBook book;
    CHECK(book.rate("plov", "ali", 5));
    CHECK(book.rate("plov", "bob", 4));
    CHECK(!book.rate("plov", "bob", 6));
    CHECK(!book.rate("plov", "bob", 0));
    CHECK(book.rate("plov", "ali", 3)); // changes the old rating
    CHECK_EQ(book.count("plov"), 2);
    CHECK_EQ(static_cast<int>(book.average("plov") * 10), 35);
    CHECK_EQ(book.ratingOf("plov", "bob"), 4);
    CHECK_EQ(book.ratingOf("soup", "bob"), 0);
    std::filesystem::path file = std::filesystem::temp_directory_path() / "pantrypal_test_ratings.txt";
    CHECK(book.save(file.string()));
    RatingBook loaded;
    CHECK(loaded.load(file.string()));
    CHECK_EQ(loaded.count("plov"), 2);
    loaded.removeUser("ali");
    CHECK_EQ(loaded.count("plov"), 1);
    std::filesystem::remove(file);
}

// Creates a small data folder that the multi-user and API tests share.
static std::filesystem::path makeSiteFolder(const std::string& name) {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream ing(dir / "ingredients.txt");
    ing << "salt | staple | 3000 | 1 kg | 1 |\negg | egg | 18000 | 10 pcs | 0 | eggs\ntomato | vegetable | 14000 | 1 kg | 0 |\n";
    std::ofstream rec(dir / "recipes.txt");
    rec << "[recipe]\nid = te\nname = Tomato Eggs\nminutes = 10\nequipment = stove\n"
           "ingredient = egg | 2\ningredient = tomato | 1\nstep = Cook. | 2\n[end]\n";
    std::ofstream html(dir / "index.html");
    html << "<!doctype html>";
    return dir;
}

static void testMultiUserApp() {
    test("several users + recipe edits");
    std::filesystem::path dir = makeSiteFolder("pantrypal_test_multi");
    PantryPalApp app(dir.string(), (dir / "state").string());
    std::vector<std::string> messages;
    CHECK(app.load(messages));

    app.useUserFolder("users/ali");
    app.pantry.add("egg", "", app.today());
    CHECK(app.savePantry());
    app.useUserFolder("users/bob");
    CHECK_EQ(app.pantry.size(), static_cast<size_t>(0)); // bob does not see ali's pantry
    app.useUserFolder("users/ali");
    CHECK(app.pantry.has("egg"));
    CHECK(std::filesystem::exists(dir / "state" / "users" / "ali" / "pantry.txt"));

    // Editing a built-in recipe keeps recipes.txt untouched and survives a restart.
    Recipe edited = *app.recipes.find("te");
    edited.steps[0].text = "Fry the tomato, then add the eggs.";
    edited.videoUrl = "https://www.youtube.com/watch?v=abcdefghijk";
    CHECK(app.updateRecipe(edited).empty());
    CHECK(app.isEdited("te"));
    edited.minutes = 0;
    CHECK(!app.updateRecipe(edited).empty()); // still validated
    PantryPalApp again(dir.string(), (dir / "state").string());
    std::vector<std::string> m2;
    CHECK(again.load(m2));
    CHECK_EQ(again.recipes.find("te")->steps[0].text, std::string("Fry the tomato, then add the eggs."));
    CHECK_EQ(again.recipes.find("te")->minutes, 10);
    CHECK(again.isEdited("te"));
    std::ifstream original(dir / "recipes.txt");
    std::string text((std::istreambuf_iterator<char>(original)), std::istreambuf_iterator<char>());
    CHECK(text.find("Fry the tomato") == std::string::npos);
    CHECK(!again.deleteUserRecipe("te")); // deleteUserRecipe never touches built-in recipes
    original.close();

    // The owner can delete a built-in recipe: hidden via deleted_recipes.txt, recipes.txt stays as shipped.
    again.favorites.toggle("te");
    CHECK(again.deleteRecipe("te"));
    CHECK(again.recipes.find("te") == nullptr);
    CHECK(!again.isEdited("te"));          // the edited copy is gone too
    CHECK(!again.favorites.contains("te"));
    CHECK(!again.deleteRecipe("te"));       // already deleted
    CHECK(!again.deleteRecipe("no-such-recipe"));
    PantryPalApp third(dir.string(), (dir / "state").string());
    std::vector<std::string> m3;
    CHECK(third.load(m3));
    CHECK(third.recipes.find("te") == nullptr); // still gone after a restart
    std::ifstream shipped(dir / "recipes.txt");
    std::string shippedText((std::istreambuf_iterator<char>(shipped)), std::istreambuf_iterator<char>());
    CHECK(shippedText.find("id = te") != std::string::npos);
    shipped.close();
    // ...and can bring it back from recipes.txt; that also survives a restart.
    CHECK_EQ(third.shippedRecipeName("te"), std::string("Tomato Eggs"));
    CHECK_EQ(third.restoreRecipe("te"), std::string(""));
    CHECK(third.recipes.find("te") != nullptr);
    CHECK(third.deletedRecipeIds().empty());
    CHECK(!third.restoreRecipe("te").empty()); // not deleted any more
    PantryPalApp fourth(dir.string(), (dir / "state").string());
    std::vector<std::string> m4;
    CHECK(fourth.load(m4));
    CHECK(fourth.recipes.find("te") != nullptr);

    // Hiding keeps the recipe but takes it off the normal list; staff can still ask for it.
    MatchQuery all;
    all.browseAll = true;
    size_t before = fourth.findRecipes(all).size();
    CHECK(fourth.setRecipeHidden("te", true));
    CHECK(!fourth.setRecipeHidden("no-such-recipe", true));
    CHECK_EQ(fourth.findRecipes(all).size(), before - 1);
    all.includeHidden = true;
    CHECK_EQ(fourth.findRecipes(all).size(), before);
    Recipe changed = *fourth.recipes.find("te");
    changed.name = "Tomato Eggs!";
    CHECK(fourth.updateRecipe(changed).empty());
    CHECK(fourth.recipes.find("te")->hidden); // an edit does not show it again
    PantryPalApp fifth(dir.string(), (dir / "state").string());
    std::vector<std::string> m5;
    CHECK(fifth.load(m5));
    CHECK(fifth.recipes.find("te")->hidden); // still hidden after a restart
    CHECK(fifth.setRecipeHidden("te", false));
    CHECK(!fifth.recipes.find("te")->hidden);
    std::filesystem::remove_all(dir);
}

// Deletes a folder even when git made some files read-only (Windows refuses to delete those).
static void removeFolder(const std::filesystem::path& dir) {
    std::error_code ignored;
    for (auto it = std::filesystem::recursive_directory_iterator(dir, ignored); it != std::filesystem::recursive_directory_iterator(); it.increment(ignored))
        std::filesystem::permissions(it->path(), std::filesystem::perms::owner_all, std::filesystem::perm_options::add, ignored);
    std::filesystem::remove_all(dir, ignored);
}

// ---- end-to-end: the same requests the browser sends ----
static HttpRequest req(const std::string& method, const std::string& path,
                       const std::map<std::string, std::string>& form = {}, const std::string& cookie = "") {
    HttpRequest r;
    r.method = method;
    r.path = path;
    r.form = form;
    r.headers["host"] = "localhost:8080";
    if (!cookie.empty()) r.headers["cookie"] = SESSION_COOKIE + "=" + cookie;
    return r;
}

static std::string tokenFrom(const HttpResponse& response) {
    auto it = response.headers.find("Set-Cookie");
    if (it == response.headers.end()) return "";
    std::string value = it->second.substr(SESSION_COOKIE.size() + 1);
    return value.substr(0, value.find(';'));
}

static bool has(const HttpResponse& response, const std::string& text) {
    return response.body.find(text) != std::string::npos;
}

static void testWebsiteApi() {
    test("website API: accounts and roles");
    std::filesystem::path dir = makeSiteFolder("pantrypal_test_api");
    PantryPalApp app(dir.string(), (dir / "state").string());
    std::vector<std::string> messages;
    CHECK(app.load(messages));
    Api api(app, dir.string());
    api.setHashRoundsForTesting(2);
    api.loadAccounts(messages);
    CHECK(!api.ensureOwner("boss", "Secret123").empty());
    CHECK(api.ensureOwner("boss", "Secret123").empty()); // only once
    // Forgotten owner password: reset from the server settings (a weak one is refused).
    CHECK(api.ensureOwner("boss", "iamtheboss", true).find("NOT reset") != std::string::npos);
    CHECK(api.ensureOwner("boss", "Kitchen2026", true).find("was reset") != std::string::npos);
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}})).status, 401);
    CHECK(api.ensureOwner("boss", "Secret123", true).find("was reset") != std::string::npos);
    {   // a password without a digit cannot create the owner, and the log says so clearly
        std::filesystem::path other = makeSiteFolder("pantrypal_test_owner");
        PantryPalApp otherApp(other.string(), (other / "state").string());
        std::vector<std::string> m;
        otherApp.load(m);
        Api otherApi(otherApp, other.string());
        otherApi.setHashRoundsForTesting(2);
        CHECK(otherApi.ensureOwner("owner", "iamtheboss").find("ERROR") != std::string::npos);
        std::filesystem::remove_all(other);
    }
    // git error messages are printed without the token.
    std::string url = "https://x-access-token:github_pat_SECRET123@github.com/me/data.git";
    std::string safe = redactSecrets("fatal: unable to access '" + url + "': 403\nremote: Permission denied\n", url);
    CHECK(safe.find("SECRET123") == std::string::npos);
    CHECK(safe.find("Permission denied") != std::string::npos);
    {   // A deploy: the new server downloads the backup, THEN the old one uploads its last photo.
        // The new server's next upload must merge that in instead of being rejected forever.
        std::filesystem::path base = std::filesystem::temp_directory_path() / "pantrypal_test_sync";
        removeFolder(base);
        std::filesystem::create_directories(base);
        std::string remote = (base / "remote.git").generic_string();
        CHECK_EQ(std::system(("git init -q --bare \"" + remote + "\"").c_str()), 0);
        // Linux paths already start with '/' (file:///tmp/...), Windows ones with a drive (file:///C:/...).
        std::string url = (remote[0] == '/' ? "file://" : "file:///") + remote;
        auto write = [](const std::filesystem::path& file, const std::string& text) {
            std::filesystem::create_directories(file.parent_path());
            std::ofstream(file) << text;
        };
        DataSync oldServer((base / "old").string(), url);
        oldServer.pullAtStartup();
        write(base / "old" / "accounts.txt", "ali\n");
        CHECK(oldServer.pushNow(api));
        DataSync newServer((base / "new").string(), url);
        CHECK(newServer.pullAtStartup().find("downloaded") != std::string::npos);
        write(base / "old" / "uploads" / "dishes" / "plov.jpg", "photo");  // uploaded just before the switch
        CHECK(oldServer.pushNow(api));
        write(base / "new" / "users" / "ali" / "pantry.txt", "egg\n");
        CHECK(newServer.pushNow(api));                                    // merged, not rejected
        DataSync restarted((base / "after").string(), url);
        restarted.pullAtStartup();
        CHECK(std::filesystem::exists(base / "after" / "uploads" / "dishes" / "plov.jpg"));
        CHECK(std::filesystem::exists(base / "after" / "users" / "ali" / "pantry.txt"));
        CHECK(std::filesystem::exists(base / "after" / "accounts.txt"));
        removeFolder(base);
    }

    CHECK_EQ(api.handle(req("GET", "/api/pantry")).status, 401);  // must log in
    CHECK_EQ(api.handle(req("GET", "/api/recipes")).status, 200); // guests may look at recipes
    CHECK_EQ(api.handle(req("GET", "/api/health")).status, 200);

    // Sign up: every field is checked in C++.
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"password", "short"}, {"password2", "short"}})).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"password", "tomato2026"}, {"password2", "tomato2027"}})).status, 400);
    HttpResponse signup = api.handle(req("POST", "/api/auth/signup",
        {{"username", "Ali"}, {"displayName", "Ali"}, {"email", "ali@example.com"}, {"password", "tomato2026"}, {"password2", "tomato2026"}}));
    CHECK_EQ(signup.status, 201);
    std::string ali = tokenFrom(signup);
    CHECK_EQ(ali.size(), static_cast<size_t>(64));
    CHECK(signup.headers.at("Set-Cookie").find("HttpOnly") != std::string::npos);
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"email", "other@example.com"}, {"password", "tomato2026"}, {"password2", "tomato2026"}})).status, 409);
    CHECK(has(api.handle(req("GET", "/api/auth/me", {}, ali)), "\"role\":\"user\""));

    // Each user has their own pantry.
    CHECK_EQ(api.handle(req("POST", "/api/pantry/add", {{"name", "eggs"}}, ali)).status, 200);
    HttpResponse login = api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}}));
    CHECK_EQ(login.status, 200);
    std::string boss = tokenFrom(login);
    CHECK(!has(api.handle(req("GET", "/api/pantry", {}, boss)), "egg"));
    CHECK(has(api.handle(req("GET", "/api/pantry", {}, ali)), "egg"));

    // Admin pages: not for users, and the owner must switch to staff mode first.
    CHECK_EQ(api.handle(req("GET", "/api/admin/users", {}, ali)).status, 403);
    CHECK_EQ(api.handle(req("GET", "/api/admin/users", {}, boss)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/auth/mode", {{"staff", "1"}}, ali)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/auth/mode", {{"staff", "1"}}, boss)).status, 200);
    HttpResponse users = api.handle(req("GET", "/api/admin/users", {}, boss));
    CHECK_EQ(users.status, 200);
    CHECK(has(users, "\"username\":\"ali\""));

    // Roles: a moderator gets only what the owner allows.
    CHECK_EQ(api.handle(req("POST", "/api/admin/role", {{"username", "ali"}, {"role", "owner"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/role", {{"username", "ali"}, {"role", "moderator"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/auth/mode", {{"staff", "1"}}, ali)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/admin/users", {}, ali)).status, 200);                     // view_users
    CHECK_EQ(api.handle(req("POST", "/api/admin/role", {{"username", "boss"}, {"role", "user"}}, ali)).status, 403); // owner only
    CHECK_EQ(api.handle(req("POST", "/api/admin/upload", {{"id", "te"}, {"kind", "photo"}}, ali)).status, 403);   // no edit_media

    // Ingredient catalog: only with edit_ingredients; ingredients.txt itself never changes.
    CHECK_EQ(api.handle(req("GET", "/api/admin/ingredients", {}, ali)).status, 403);
    CHECK_EQ(api.handle(req("GET", "/api/admin/ingredients", {}, boss)).status, 200);
    std::map<std::string, std::string> kiwi = {{"isNew", "1"}, {"name", " Kiwi "}, {"category", "fruit"}, {"price", "20000"},
                                               {"unit", "1 kg"}, {"staple", "0"}, {"aliases", "kiwis, Kivi, kiwi"}, {"icon", "🥝"}};
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", kiwi, ali)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", kiwi, boss)).status, 200);
    CHECK(app.catalog.find("kivi") != nullptr && app.catalog.find("kivi")->icon == "🥝");
    CHECK_EQ(app.catalog.find("kiwi")->aliases.size(), static_cast<size_t>(2)); // the name itself is dropped
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", kiwi, boss)).status, 400);  // already exists
    std::map<std::string, std::string> bad = kiwi;
    bad["name"] = "lime"; bad["aliases"] = "eggs";                                              // alias of egg
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", bad, boss)).status, 400);
    bad["aliases"] = ""; bad["price"] = "cheap";
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", bad, boss)).status, 400);
    bad["price"] = "5"; bad["unit"] = "";
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", bad, boss)).status, 400);
    bad["unit"] = "1 kg"; bad["category"] = "a very long group name here";
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", bad, boss)).status, 400);
    std::map<std::string, std::string> tomato = {{"isNew", "0"}, {"name", "tomato"}, {"category", "fruit"}, {"price", "15000"},
                                                 {"unit", "1 kg"}, {"staple", "0"}, {"aliases", "pomidor"}, {"icon", "🍅"}};
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/save", tomato, boss)).status, 200);
    CHECK_EQ(app.catalog.find("pomidor")->category, std::string("fruit"));
    CHECK(has(api.handle(req("GET", "/api/bootstrap", {}, boss)), "\"icon\":\"🍅\""));
    // A recipe uses tomato, so it cannot be removed; kiwi can.
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/delete", {{"name", "tomato"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/delete", {{"name", "kiwi"}}, boss)).status, 200);
    CHECK(app.catalog.find("kiwi") == nullptr);
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/delete", {{"name", "salt"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/reset", {{"name", "kiwi"}}, boss)).status, 400); // not built-in
    // Groups: emoji and rename; the diet groups keep their names.
    CHECK_EQ(api.handle(req("POST", "/api/admin/groups/icon", {{"group", "fruit"}, {"icon", "🍓"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/admin/groups/icon", {{"group", "nothing"}, {"icon", "🍓"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/groups/rename", {{"group", "egg"}, {"to", "eggs and co"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/groups/rename", {{"group", "fruit"}, {"to", "fresh"}}, boss)).status, 200);
    CHECK_EQ(app.catalog.find("tomato")->category, std::string("fresh"));
    CHECK(has(api.handle(req("GET", "/api/bootstrap", {}, boss)), "\"groupIcons\":{\"fresh\":\"🍓\"}"));
    {   // after a restart everything is still there
        PantryPalApp again(dir.string(), (dir / "state").string());
        std::vector<std::string> m;
        CHECK(again.load(m));
        CHECK(again.catalog.find("salt") == nullptr);
        CHECK(again.catalog.find("kiwi") == nullptr);
        CHECK_EQ(again.catalog.find("tomato")->icon, std::string("🍅"));
        CHECK_EQ(again.catalog.find("tomato")->category, std::string("fresh"));
        CHECK_EQ(again.groupIcons().at("fresh"), std::string("🍓"));
        CHECK(again.recipes.find("te") != nullptr); // the recipe still loads with the changed tomato
        CHECK_EQ(again.deletedIngredients().size(), static_cast<size_t>(1));
    }
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/reset", {{"name", "salt"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/admin/ingredients/reset", {{"name", "tomato"}}, boss)).status, 200);
    CHECK(app.catalog.find("salt") != nullptr && app.catalog.find("salt")->staple);
    CHECK_EQ(app.catalog.find("tomato")->category, std::string("vegetable"));
    CHECK(app.deletedIngredients().empty() && !app.isIngredientEdited("tomato"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/ban", {{"username", "boss"}, {"banned", "1"}}, ali)).status, 403);

    // Recipes: authors edit their own; ratings 1-5 only.
    HttpResponse created = api.handle(req("POST", "/api/recipes/create",
        {{"name", "Egg Toast"}, {"minutes", "5"}, {"servings", "1"}, {"equipment", "stove"},
         {"ingredients", "egg | 1"}, {"steps", "Fry the egg. | 45s"}}, boss));
    CHECK_EQ(created.status, 201);
    CHECK_EQ(api.handle(req("POST", "/api/recipes/rate", {{"id", "egg-toast"}, {"stars", "5"}}, ali)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/recipes/rate", {{"id", "egg-toast"}, {"stars", "9"}}, ali)).status, 400);
    CHECK(has(api.handle(req("GET", "/api/recipe", {{"id", "egg-toast"}}, ali)), "\"ratingTenths\":50"));
    std::map<std::string, std::string> edit = {{"id", "te"}, {"name", "Tomato Eggs"}, {"minutes", "12"}, {"servings", "1"},
        {"equipment", "stove"}, {"ingredients", "egg | 2\ntomato | 1"}, {"steps", "Cook well. | 2"}, {"video", "not a link"}};
    CHECK_EQ(api.handle(req("POST", "/api/recipes/update", edit, ali)).status, 400); // bad YouTube link
    edit["video"] = "";
    CHECK_EQ(api.handle(req("POST", "/api/recipes/update", edit, ali)).status, 200); // moderator: edit_recipes
    CHECK_EQ(app.recipes.find("te")->minutes, 12);

    // Upload: the file type is checked from its first bytes.
    HttpRequest upload = req("POST", "/api/admin/upload", {}, boss);
    upload.query = {{"id", "te"}, {"kind", "photo"}};
    upload.body = "MZ this is not a picture";
    CHECK_EQ(api.handle(upload).status, 400);
    upload.body = std::string("\xFF\xD8\xFF\xE0") + "fake jpeg";
    CHECK_EQ(api.handle(upload).status, 200);
    CHECK(has(api.handle(req("GET", "/api/recipe", {{"id", "te"}}, ali)), "/media/dishes/te.jpg?v="));

    // A bad drawn animation can be turned off, so the step shows no picture; and brought back.
    std::map<std::string, std::string> anim = {{"id", "te"}, {"kind", "animation"}, {"step", "1"}};
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/remove", anim, ali)).status, 403); // no edit_media
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/remove", {{"id", "te"}, {"kind", "animation"}, {"step", "9"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/remove", anim, boss)).status, 200);
    HttpResponse noPicture = api.handle(req("GET", "/api/recipe", {{"id", "te"}}, boss));
    CHECK(has(noPicture, "\"animationOff\":true,\"animations\":[]"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/remove", anim, boss)).status, 400); // already off
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/restore", anim, boss)).status, 200);
    CHECK(has(api.handle(req("GET", "/api/recipe", {{"id", "te"}}, boss)), "\"animationOff\":false"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/media/restore", anim, boss)).status, 400); // nothing to bring back

    // Blocking logs the user out at once.
    CHECK_EQ(api.handle(req("POST", "/api/admin/ban", {{"username", "ali"}, {"banned", "1"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/pantry", {}, ali)).status, 401);
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "ali"}, {"password", "tomato2026"}})).status, 403);

    // Too many wrong passwords lock the account for a while.
    for (int i = 0; i < MAX_LOGIN_FAILURES; i++) api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "wrong1234"}}));
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}})).status, 429);

    // A form on another website cannot use the owner's cookie.
    HttpRequest evil = req("POST", "/api/pantry/clear", {}, boss);
    evil.headers["origin"] = "https://evil.example";
    CHECK_EQ(api.handle(evil).status, 403);
    CHECK_EQ(cookieValue("a=1; pp_session=xyz; b=2", "pp_session"), std::string("xyz"));
    CHECK_EQ(cookieValue("a=1", "pp_session"), std::string(""));

    // Logging out ends the session.
    CHECK_EQ(api.handle(req("POST", "/api/auth/logout", {}, boss)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/pantry", {}, boss)).status, 401);
    std::filesystem::remove_all(dir);
}

// Reads the outbox (emails written while no email service is set up) and returns the text after 'marker'
// up to the end of that line, from the LAST email that contains it.
static std::string fromOutbox(const Api& api, const std::string& marker) {
    std::ifstream file(api.outboxFile());
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    size_t pos = text.rfind(marker);
    if (pos == std::string::npos) return "";
    pos += marker.size();
    return text.substr(pos, text.find('\n', pos) - pos);
}

static void testEmailAndGoogle() {
    test("email addresses and Google answers");
    CHECK(checkEmail("ali@gmail.com").empty());
    CHECK(checkEmail("ali.v+food@mail.uz").empty());
    CHECK(!checkEmail("").empty());
    CHECK(!checkEmail("ali@gmail").empty());
    CHECK(!checkEmail("ali gmail.com").empty());
    CHECK(!checkEmail("a@b@c.com").empty());
    CHECK(!checkEmail("ali@x.com|admin").empty());
    CHECK_EQ(normalizeEmail("  Ali@Gmail.COM "), std::string("ali@gmail.com"));
    AccountStore names;
    CHECK_EQ(names.freeUsernameFor("Ali.Valiyev@gmail.com"), std::string("ali_valiyev"));
    CHECK_EQ(names.freeUsernameFor("007@gmail.com"), std::string("cook007"));

    std::string answer = R"({"iss":"https://accounts.google.com","aud":"my-id","sub":"123","email":"Ali@gmail.com",)"
                         R"("email_verified":"true","exp":"9999999999","name":"Ali \u0412"})";
    GoogleIdentity who;
    CHECK(checkGoogleAnswer(answer, "my-id", 1000, who).empty());
    CHECK_EQ(who.email, std::string("ali@gmail.com"));
    CHECK_EQ(who.googleId, std::string("123"));
    CHECK_EQ(who.name, std::string("Ali \xD0\x92"));                     // \u0412 = Cyrillic В in UTF-8
    CHECK(!checkGoogleAnswer(answer, "someone-else", 1000, who).empty());  // made for another website
    CHECK(!checkGoogleAnswer(answer, "my-id", 99999999999LL, who).empty()); // expired
    CHECK(looksLikeGoogleToken("eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiIxIn0.abc-_123"));
    CHECK(!looksLikeGoogleToken("abc\" & del *.* & echo hacked"));       // never reaches the command line
    CHECK(emailHtml("a<b>\nhttps://x.com/a?b=1").find("<a href=\"https://x.com/a?b=1\">") != std::string::npos);
    CHECK(emailHtml("<script>").find("<script>") == std::string::npos);

    test("website API: email verification, password reset, newsletter");
    std::filesystem::path dir = makeSiteFolder("pantrypal_test_email");
    PantryPalApp app(dir.string(), (dir / "state").string());
    std::vector<std::string> messages;
    CHECK(app.load(messages));
    Api api(app, dir.string());
    api.setHashRoundsForTesting(2);
    api.loadAccounts(messages);
    api.ensureOwner("boss", "Secret123");

    // Sign-up needs only a username and a password; the email is added later on the account page.
    HttpResponse noEmail = api.handle(req("POST", "/api/auth/signup", {{"username", "nomail"}, {"password", "tomato2026"}, {"password2", "tomato2026"}}));
    CHECK_EQ(noEmail.status, 201);
    CHECK(has(noEmail, "\"email\":\"\""));
    // An email sent at sign-up is still checked; the site can be used before the address is confirmed.
    std::map<std::string, std::string> form = {{"username", "zara"}, {"password", "tomato2026"}, {"password2", "tomato2026"}, {"email", "not-an-email"}};
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", form)).status, 400);
    form["email"] = "Zara@Example.com";
    HttpResponse signup = api.handle(req("POST", "/api/auth/signup", form));
    CHECK_EQ(signup.status, 201);
    std::string zara = tokenFrom(signup);
    CHECK(has(signup, "\"emailVerified\":false"));
    CHECK_EQ(api.handle(req("GET", "/api/pantry", {}, zara)).status, 200);
    form["username"] = "zara2";
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", form)).status, 409); // same email twice

    // The emailed link verifies the address; a changed link does not.
    std::string query = fromOutbox(api, "/api/auth/verify?");
    CHECK(!query.empty());
    HttpRequest verify = req("GET", "/api/auth/verify");
    verify.query = parseUrlEncoded(query);
    HttpRequest forged = verify;
    forged.query["t"] = std::string(64, 'a');
    CHECK_EQ(api.handle(forged).headers["Location"], std::string("/#/notice/verify-failed"));
    HttpResponse verified = api.handle(verify);
    CHECK_EQ(verified.status, 302);
    CHECK_EQ(verified.headers["Location"], std::string("/#/notice/verified"));
    CHECK(has(api.handle(req("GET", "/api/auth/me", {}, zara)), "\"emailVerified\":true"));
    CHECK_EQ(api.handle(req("POST", "/api/auth/email/resend", {}, zara)).status, 400); // already verified

    // Logging in with the email instead of the username works too.
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "zara@example.com"}, {"password", "tomato2026"}})).status, 200);

    // Forgotten password: the link works once.
    CHECK_EQ(api.handle(req("POST", "/api/auth/forgot", {{"who", "nobody@example.com"}})).status, 200); // same answer
    CHECK_EQ(api.handle(req("POST", "/api/auth/forgot", {{"who", "zara@example.com"}})).status, 200);
    std::vector<std::string> parts = split(fromOutbox(api, "/#/reset/"), '.');
    CHECK_EQ(parts.size(), static_cast<size_t>(3));
    if (parts.size() == 3) {
        std::map<std::string, std::string> reset = {{"u", parts[0]}, {"x", parts[1]}, {"t", parts[2]},
                                                    {"password", "pepper2027"}, {"password2", "pepper2027"}};
        reset["password2"] = "different1";
        CHECK_EQ(api.handle(req("POST", "/api/auth/reset", reset)).status, 400);
        reset["password2"] = "pepper2027";
        CHECK_EQ(api.handle(req("POST", "/api/auth/reset", reset)).status, 200);
        CHECK_EQ(api.handle(req("POST", "/api/auth/reset", reset)).status, 400); // used up
        CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "zara"}, {"password", "pepper2027"}})).status, 200);
    }

    // Newsletter: only for staff with the permission; every email has an unsubscribe link.
    std::string boss = tokenFrom(api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}})));
    zara = tokenFrom(api.handle(req("POST", "/api/auth/login", {{"username", "zara"}, {"password", "pepper2027"}})));
    api.handle(req("POST", "/api/auth/mode", {{"staff", "1"}}, boss));
    CHECK_EQ(api.handle(req("GET", "/api/admin/email", {}, zara)).status, 403);
    CHECK(has(api.handle(req("GET", "/api/admin/email", {}, boss)), "\"verified\":1"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/email/send", {{"subject", ""}, {"message", "Hi"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/email/send", {{"subject", "New"}, {"message", "Hi"}, {"audience", "me"}}, boss)).status, 400); // boss has no email
    CHECK_EQ(api.handle(req("POST", "/api/admin/email/send", {{"subject", "New recipes"}, {"message", "Try plov!"}}, boss)).status, 200);
    std::string unsubscribe = fromOutbox(api, "/api/auth/unsubscribe?");
    CHECK(!unsubscribe.empty());
    HttpRequest unsub = req("GET", "/api/auth/unsubscribe");
    unsub.query = parseUrlEncoded(unsubscribe);
    CHECK_EQ(api.handle(unsub).headers["Location"], std::string("/#/notice/unsubscribed"));
    CHECK(has(api.handle(req("GET", "/api/admin/email", {}, boss)), "\"verified\":0"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/email/send", {{"subject", "Again"}, {"message", "Hi"}}, boss)).status, 400); // nobody left

    test("website API: Google sign-in");
    GoogleIdentity fake{"g-1", "lola@gmail.com", "Lola", ""};
    std::string fakeError;
    api.setGoogleVerifierForTesting([&](const std::string&, GoogleIdentity& out) {
        out = fake;
        return fakeError;
    });
    // An unverified account that merely typed lola's address must not be handed to her.
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "fake"}, {"email", "lola@gmail.com"},
                                                         {"password", "tomato2026"}, {"password2", "tomato2026"}})).status, 201);
    HttpResponse google = api.handle(req("POST", "/api/auth/google", {{"credential", "x"}}));
    CHECK_EQ(google.status, 201);
    CHECK(has(google, "\"username\":\"lola\""));
    CHECK(has(google, "\"emailVerified\":true"));
    CHECK(has(google, "\"hasPassword\":false"));
    std::string lola = tokenFrom(google);
    CHECK_EQ(api.handle(req("POST", "/api/auth/google", {{"credential", "x"}})).status, 200); // same person again
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "lola"}, {"password", "anything1"}})).status, 401);
    // A Google account can add a first password without knowing an old one.
    CHECK_EQ(api.handle(req("POST", "/api/auth/password", {{"password", "garlic2026"}, {"password2", "garlic2026"}}, lola)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/auth/login", {{"username", "lola"}, {"password", "garlic2026"}})).status, 200);
    fakeError = "Google sign-in failed.";
    CHECK_EQ(api.handle(req("POST", "/api/auth/google", {{"credential", "x"}})).status, 401);

    test("website: HEAD, ETag and the login lock per address");
    HttpResponse headPage = api.handle(req("HEAD", "/index.html"));
    CHECK_EQ(headPage.status, 200);
    CHECK(buildResponse(headPage).find("<!doctype") == std::string::npos); // headers only
    CHECK(buildResponse(headPage).find("Content-Length: 15") != std::string::npos);
    HttpRequest again = req("GET", "/index.html");
    again.headers["if-none-match"] = headPage.headers["ETag"];
    CHECK_EQ(api.handle(again).status, 304);
    // Wrong passwords from one address lock only that address, not the real owner somewhere else.
    for (int i = 0; i < MAX_LOGIN_FAILURES; i++) {
        HttpRequest bad = req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "wrong1234"}});
        bad.headers["x-forwarded-for"] = "1.2.3.4";
        api.handle(bad);
    }
    HttpRequest attacker = req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}});
    attacker.headers["x-forwarded-for"] = "1.2.3.4";
    CHECK_EQ(api.handle(attacker).status, 429);
    HttpRequest realOwner = attacker;
    realOwner.headers["x-forwarded-for"] = "5.6.7.8";
    CHECK_EQ(api.handle(realOwner).status, 200);
    // Typing a fake first address does not help: the proxy's address (the last one) counts.
    attacker.headers["x-forwarded-for"] = "9.9.9.9, 1.2.3.4";
    CHECK_EQ(api.handle(attacker).status, 429);
    std::filesystem::remove_all(dir);
}

static void testCommunityAndTranslations() {
    test("community: likes, comments, files");
    CommunityBook book;
    CHECK(book.vote("soup", "ali", 1));
    CHECK(book.vote("soup", "bob", -1));
    CHECK(!book.vote("soup", "zara", 2));           // only -1, 0, +1
    CHECK(book.vote("soup", "zara", 1));
    CHECK_EQ(book.likes("soup"), 2);
    CHECK_EQ(book.dislikes("soup"), 1);
    CHECK(book.vote("soup", "zara", 0));             // taking the vote back
    CHECK_EQ(book.likes("soup"), 1);
    CHECK_EQ(book.voteOf("soup", "bob"), -1);
    Comment added;
    CHECK(!book.addComment("soup", "ali", "   ", 0, 100, added).empty());               // empty
    CHECK(!book.addComment("soup", "ali", std::string(601, 'a'), 0, 100, added).empty()); // too long
    CHECK(!book.addComment("soup", "ali", "bad \x07 bell", 0, 100, added).empty());       // control character
    CHECK(!book.addComment("soup", "ali", "ok", 6, 100, added).empty());                  // stars 0..5
    // 600 Russian letters are 1200 bytes but still allowed: letters are counted, not bytes.
    std::string russian;
    for (int i = 0; i < 600; i++) russian += "\xD0\xB0";
    CHECK(book.addComment("soup", "ali", russian, 0, 100, added).empty());
    CHECK(book.addComment("soup", "bob", "Great | soup\nwith \\ garlic", 5, 200, added).empty());
    CHECK_EQ(added.id, 2);
    CHECK_EQ(book.commentCount("soup"), 2);
    CHECK_EQ(book.commentsFor("soup")[0].author, std::string("bob")); // newest first
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "pantrypal_test_community";
    std::filesystem::create_directories(dir);
    CHECK(book.save((dir / "v.txt").string(), (dir / "c.txt").string()));
    CommunityBook loaded;
    loaded.load((dir / "v.txt").string(), (dir / "c.txt").string());
    CHECK_EQ(loaded.likes("soup"), 1);
    CHECK_EQ(loaded.commentCount("soup"), 2);
    CHECK_EQ(loaded.commentsFor("soup")[0].text, std::string("Great | soup\nwith \\ garlic")); // '|', new line, '\' survive
    CHECK_EQ(loaded.commentsFor("soup")[0].stars, 5);
    CHECK(loaded.addComment("soup", "ali", "next", 0, 300, added).empty());
    CHECK_EQ(added.id, 3); // ids keep growing after loading
    CHECK(loaded.removeComment(1));
    CHECK(!loaded.removeComment(1));
    loaded.removeUser("bob");
    CHECK_EQ(loaded.commentCount("soup"), 1);
    CHECK_EQ(loaded.dislikes("soup"), 0);
    loaded.removeRecipe("soup");
    CHECK_EQ(loaded.likes("soup"), 0);
    std::filesystem::remove_all(dir);

    test("community: ranking");
    CHECK(wilsonLowerBound(0, 0) == 0);
    CHECK(wilsonLowerBound(90, 100) > wilsonLowerBound(1, 1));   // many votes beat one lucky vote
    CHECK(wilsonLowerBound(40, 45) > wilsonLowerBound(4, 5));
    CommunitySignals loved, unknown, hated;
    loved.likes = 40; loved.dislikes = 5; loved.ageDays = 60;
    unknown.ageDays = 60;
    hated.likes = 1; hated.dislikes = 9; hated.ageDays = 0;
    CHECK(qualityScore(loved) > qualityScore(unknown));
    CommunitySignals stars5 = unknown, stars1 = unknown;
    stars5.ratingCount = 10; stars5.ratingAverage = 5;
    stars1.ratingCount = 10; stars1.ratingAverage = 1;
    CHECK(qualityScore(stars5) > qualityScore(stars1));
    CommunitySignals fresh = unknown;
    fresh.ageDays = 0;
    CHECK(forYouScore(fresh) > forYouScore(unknown));           // new recipes get a chance
    CHECK(forYouScore(loved) > forYouScore(fresh));             // but a loved recipe still wins
    CHECK(forYouScore(hated) < forYouScore(fresh));             // a disliked new recipe sinks
    CommunitySignals cookable = unknown;
    cookable.pantryPercent = 100;
    CHECK(forYouScore(cookable) > forYouScore(unknown));        // "you can cook it now" moves it up

    test("translations");
    std::filesystem::path tdir = std::filesystem::temp_directory_path() / "pantrypal_test_tr";
    std::filesystem::create_directories(tdir);
    {
        std::ofstream f(tdir / "tr.txt");
        f << "# test\n[ingredients]\negg = яйцо\n[words]\npcs = шт.\na pinch = щепотка\na = один\n"
             "[recipe te]\nname = Яйца с помидором\nstep = Готовьте.\n[recipe two]\nstep = Один.\n[oops]\n";
    }
    Translations tr;
    std::vector<std::string> problems;
    CHECK(tr.loadFromFile("ru", (tdir / "tr.txt").string(), problems));
    CHECK_EQ(problems.size(), static_cast<size_t>(1)); // the unknown [oops] section is reported
    CHECK_EQ(tr.pick("RU"), std::string("ru"));
    CHECK_EQ(tr.pick("de"), std::string("en"));
    CHECK_EQ(tr.ingredient("ru", "egg"), std::string("яйцо"));
    CHECK_EQ(tr.ingredient("ru", "tomato"), std::string("tomato")); // no translation: English stays
    CHECK_EQ(tr.ingredient("en", "egg"), std::string("egg"));
    CHECK_EQ(tr.amount("ru", "2 pcs"), std::string("2 шт."));
    CHECK_EQ(tr.amount("ru", "a pinch"), std::string("щепотка"));     // the longest phrase wins
    CHECK_EQ(tr.amount("ru", "spicy apcs"), std::string("spicy apcs")); // only whole words
    CHECK_EQ(tr.recipeName("ru", "te", "Tomato Eggs"), std::string("Яйца с помидором"));
    CHECK_EQ(tr.recipeDescription("ru", "te", "Short."), std::string("Short."));
    CHECK_EQ(tr.steps("ru", "te", {"Cook."})[0], std::string("Готовьте."));
    // The owner added a step: a shifted translation would be wrong, so English is shown.
    CHECK_EQ(tr.steps("ru", "te", {"Cook.", "Eat."})[0], std::string("Cook."));
    std::filesystem::remove_all(tdir);

    // The shipped translation files cover every recipe with the right number of steps.
    PantryPalApp real("data", "data");
    std::vector<std::string> realMessages;
    if (real.load(realMessages)) {
        for (const std::string& language : {std::string("ru"), std::string("uz")}) {
            CHECK_EQ(real.translations.recipeCount(language), static_cast<int>(real.recipes.all().size()) -
                                                                   static_cast<int>(std::count_if(real.recipes.all().begin(), real.recipes.all().end(),
                                                                                                  [](const Recipe& r) { return r.userCreated; })));
            for (const Recipe& r : real.recipes.all()) {
                if (r.userCreated) continue;
                std::vector<std::string> english;
                for (const Step& s : r.steps) english.push_back(s.text);
                if (real.translations.steps(language, r.id, english) == english) {
                    std::cout << "  no " << language << " steps for " << r.id << "\n";
                    failed++;
                }
            }
            for (const Ingredient& i : real.catalog.all()) CHECK(real.translations.ingredient(language, i.name) != i.name || i.name == "lavash" ||
                                                                 i.name == "paprika" || i.name == "cumin" || i.name == "oregano" || i.name == "ketchup");
        }
        for (const std::string& m : realMessages) CHECK(m.find("[translations]") == std::string::npos);
    }

    test("website API: community, languages, Google redirect");
    std::filesystem::path site = makeSiteFolder("pantrypal_test_community_api");
    {
        std::ofstream f(site / "translations_ru.txt");
        f << "[ingredients]\negg = яйцо\n[recipe te]\nname = Яйца с помидором\nstep = Готовьте.\n";
    }
    PantryPalApp app(site.string(), (site / "state").string());
    std::vector<std::string> messages;
    CHECK(app.load(messages));
    Api api(app, site.string());
    api.setHashRoundsForTesting(2);
    api.loadAccounts(messages);
    api.ensureOwner("boss", "Secret123");
    auto signup = [&](const std::string& name) {
        return tokenFrom(api.handle(req("POST", "/api/auth/signup", {{"username", name}, {"email", name + "@mail.uz"},
                                                                     {"password", "tomato2026"}, {"password2", "tomato2026"}})));
    };
    std::string chef = signup("chef"), fan = signup("fan"), troll = signup("troll");
    std::string boss = tokenFrom(api.handle(req("POST", "/api/auth/login", {{"username", "boss"}, {"password", "Secret123"}})));

    // Language: header or ?lang=, recipe name, steps and ingredient labels come back translated.
    HttpRequest ru = req("GET", "/api/recipe");
    ru.query["id"] = "te";
    ru.headers["x-lang"] = "ru";
    HttpResponse detail = api.handle(ru);
    CHECK(has(detail, "\"name\":\"Яйца с помидором\""));
    CHECK(has(detail, "\"text\":\"Готовьте.\""));
    CHECK(has(detail, "\"english\":\"Cook.\""));
    CHECK(has(detail, "\"label\":\"яйцо\""));
    CHECK(has(detail, "\"name\":\"egg\"")); // the English key stays for every action
    ru.query["lang"] = "en";                  // the editor asks for the English master text
    CHECK(has(api.handle(ru), "\"name\":\"Tomato Eggs\""));
    HttpRequest search = req("GET", "/api/recipes");
    search.query["search"] = "помидор";
    search.query["browse"] = "1";
    search.headers["x-lang"] = "ru";
    CHECK(has(api.handle(search), "\"id\":\"te\"")); // found by its Russian name

    // Sharing a recipe puts it on the community page with today's date.
    HttpResponse made = api.handle(req("POST", "/api/recipes/create", {{"name", "Chef Eggs"}, {"minutes", "5"},
                                                                      {"ingredients", "egg | 2"}, {"steps", "Fry. | 2"}}, chef));
    CHECK_EQ(made.status, 201);
    HttpResponse list = api.handle(req("GET", "/api/community"));         // guests may look
    CHECK_EQ(list.status, 200);
    CHECK(has(list, "\"id\":\"chef-eggs\""));
    CHECK(!has(list, "\"id\":\"te\""));                                    // built-in recipes are not "community"
    CHECK(has(list, "\"created\":\"" + app.today() + "\""));
    HttpRequest badSort = req("GET", "/api/community");
    badSort.query["sort"] = "random";
    CHECK_EQ(api.handle(badSort).status, 400);

    // Votes: one per person, not for your own recipe, guests cannot vote.
    CHECK_EQ(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "1"}})).status, 401);
    CHECK_EQ(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "1"}}, chef)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "5"}}, fan)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/community/vote", {{"id", "nope"}, {"value", "1"}}, fan)).status, 404);
    CHECK(has(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "1"}}, fan)), "\"likes\":1"));
    CHECK(has(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "1"}}, fan)), "\"likes\":1")); // twice = still one
    CHECK(has(api.handle(req("POST", "/api/community/vote", {{"id", "chef-eggs"}, {"value", "-1"}}, troll)), "\"dislikes\":1"));

    // Comments and reviews.
    CHECK_EQ(api.handle(req("POST", "/api/community/comment", {{"id", "chef-eggs"}, {"text", "Mine!"}, {"stars", "5"}}, chef)).status, 403);
    HttpResponse review = api.handle(req("POST", "/api/community/comment", {{"id", "chef-eggs"}, {"text", "<b>Tasty</b>"}, {"stars", "4"}}, fan));
    CHECK_EQ(review.status, 201);
    CHECK(has(review, "\"myRating\":4"));                                   // a review is also a star rating
    CHECK(has(review, "\\u003cb>") || has(review, "<b>Tasty</b>"));        // stored as typed, the page escapes it
    CHECK_EQ(api.handle(req("POST", "/api/community/comment", {{"id", "chef-eggs"}, {"text", "again"}}, fan)).status, 429); // too fast
    CHECK_EQ(api.handle(req("POST", "/api/community/comment", {{"id", "chef-eggs"}, {"text", ""}}, troll)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/community/comment", {{"id", "chef-eggs"}, {"text", "Bad recipe"}}, troll)).status, 201);
    HttpRequest comments = req("GET", "/api/community/comments");
    comments.query["id"] = "chef-eggs";
    HttpResponse thread = api.handle(comments);
    CHECK(has(thread, "\"authorName\":\"troll\""));
    CHECK(has(thread, "\"canVote\":false"));                                 // guest
    HttpRequest top = req("GET", "/api/community", {}, fan);
    top.query["sort"] = "top";
    CHECK(has(api.handle(top), "chef-eggs"));

    // Deleting: authors delete their own comments, moderators everybody's, others nobody's.
    int trollComment = app.community.commentsFor("chef-eggs")[0].id;
    std::string idText = std::to_string(trollComment);
    CHECK_EQ(api.handle(req("POST", "/api/community/comment/delete", {{"commentId", idText}}, fan)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/auth/mode", {{"staff", "1"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/community/comment/delete", {{"commentId", idText}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("POST", "/api/community/comment/delete", {{"commentId", idText}}, boss)).status, 404);
    CHECK_EQ(app.community.commentCount("chef-eggs"), 1);
    // Everything is saved in the state folder and survives a restart.
    CommunityBook again;
    again.load((site / "state" / "community_votes.txt").string(), (site / "state" / "community_comments.txt").string());
    CHECK_EQ(again.likes("chef-eggs"), 1);
    CHECK_EQ(again.commentCount("chef-eggs"), 1);
    // Deleting the recipe removes its votes and comments too.
    CHECK_EQ(api.handle(req("POST", "/api/recipes/delete", {{"id", "chef-eggs"}}, chef)).status, 200);
    CHECK_EQ(app.community.commentCount("chef-eggs"), 0);

    // Google redirect sign-in: /start sends the browser to Google with a signed state, /callback checks it.
    api.setGoogleClientId("my-id.apps.googleusercontent.com");
    HttpResponse start = api.handle(req("GET", "/api/auth/google/start"));
    CHECK_EQ(start.status, 302);
    std::string location = start.headers["Location"];
    CHECK(startsWith(location, "https://accounts.google.com/o/oauth2/v2/auth?client_id=my-id.apps.googleusercontent.com"));
    CHECK(location.find("redirect_uri=http%3A%2F%2Flocalhost%3A8080%2Fapi%2Fauth%2Fgoogle%2Fcallback") != std::string::npos);
    std::string state = location.substr(location.find("&state=") + 7);
    state = state.substr(0, state.find('&'));
    GoogleIdentity fakeGoogle{"g-77", "nodir@gmail.com", "Nodir", state};
    api.setGoogleVerifierForTesting([&](const std::string&, GoogleIdentity& out) {
        out = fakeGoogle;
        return std::string();
    });
    HttpRequest back = req("POST", "/api/auth/google/callback", {{"id_token", "x.y.z"}, {"state", state}});
    back.headers["origin"] = "https://accounts.google.com"; // Google's form is allowed to post here
    HttpResponse cb = api.handle(back);
    CHECK_EQ(cb.status, 302);
    CHECK_EQ(cb.headers["Location"], std::string("/#/"));
    CHECK(!tokenFrom(cb).empty());
    CHECK(app.recipes.find("te") != nullptr);
    // Built-in recipes: normal users may not delete them, the owner (in owner mode) may.
    CHECK_EQ(api.handle(req("POST", "/api/recipes/delete", {{"id", "te"}}, fan)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/recipes/delete", {{"id", "te"}}, boss)).status, 200);
    CHECK(app.recipes.find("te") == nullptr);
    CHECK_EQ(api.handle(req("POST", "/api/recipes/delete", {{"id", "te"}}, boss)).status, 404);
    // The owner panel lists it as deleted and can restore it; normal users cannot.
    CHECK(has(api.handle(req("GET", "/api/admin/recipes", {}, boss)), "\"deleted\":[{\"id\":\"te\""));
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/restore", {{"id", "te"}}, fan)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/restore", {{"id", "te"}}, boss)).status, 200);
    CHECK(app.recipes.find("te") != nullptr);
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/restore", {{"id", "te"}}, boss)).status, 400);
    // Hiding: only staff who may delete recipes; hidden recipes look "not found" to everyone else.
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/hide", {{"id", "te"}, {"hidden", "1"}}, fan)).status, 403);
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/hide", {{"id", "te"}, {"hidden", "maybe"}}, boss)).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/hide", {{"id", "nope"}, {"hidden", "1"}}, boss)).status, 404);
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/hide", {{"id", "te"}, {"hidden", "1"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/recipe", {{"id", "te"}}, fan)).status, 404);
    CHECK_EQ(api.handle(req("GET", "/api/recipe", {{"id", "te"}})).status, 404); // guest
    CHECK(!has(api.handle(req("GET", "/api/recipes", {{"browse", "1"}}, fan)), "\"id\":\"te\""));
    CHECK_EQ(api.handle(req("POST", "/api/favorites/toggle", {{"id", "te"}}, fan)).status, 404);
    HttpResponse staffView = api.handle(req("GET", "/api/recipe", {{"id", "te"}}, boss));
    CHECK_EQ(staffView.status, 200);
    CHECK(has(staffView, "\"hidden\":true") && has(staffView, "\"canHide\":true"));
    CHECK(has(api.handle(req("GET", "/api/recipes", {{"browse", "1"}}, boss)), "\"id\":\"te\""));
    CHECK(has(api.handle(req("GET", "/api/admin/recipes", {}, boss)), "\"hidden\":true"));
    CHECK_EQ(api.handle(req("POST", "/api/admin/recipes/hide", {{"id", "te"}, {"hidden", "0"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/recipe", {{"id", "te"}}, fan)).status, 200);
    HttpRequest forged = back;
    forged.form["state"] = "9999999999.abc";                    // not signed by us
    CHECK_EQ(api.handle(forged).headers["Location"], std::string("/#/notice/google-failed"));
    fakeGoogle.nonce = "other";                                  // ticket made for another sign-in
    CHECK_EQ(api.handle(back).headers["Location"], std::string("/#/notice/google-failed"));
    HttpRequest otherSite = req("POST", "/api/auth/google/callback", {{"id_token", "x"}, {"state", state}});
    otherSite.headers["origin"] = "https://evil.example";
    CHECK_EQ(api.handle(otherSite).status, 403);                  // only Google may post here
    std::filesystem::remove_all(site);
}

int main() {
    std::cout << "Running PantryPal tests...\n";
    testStringUtils();
    testDates();
    testResolver();
    testCatalogFile();
    testRecipeParsing();
    testHiddenKey();
    testTimersAndVideoLinks();
    testRecipeRoundTrip();
    testMatcher();
    testUserDataFiles();
    testAppWorkflow();
    testHttpAndJson();
    testTechniques();
    testRealDataFiles();
    testSecurity();
    testAccountRules();
    testAccountStore();
    testSessionsAndPermissions();
    testRatings();
    testMultiUserApp();
    testWebsiteApi();
    testEmailAndGoogle();
    testCommunityAndTranslations();
    std::cout << "\n" << passed << " checks passed, " << failed << " failed.\n";
    return failed == 0 ? 0 : 1;
}
