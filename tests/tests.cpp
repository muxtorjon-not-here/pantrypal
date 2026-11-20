// tests.cpp - automatic tests for PantryPal (no external library needed).
// Build with build.bat / build.sh and run build/pantrypal_tests.
// Every CHECK prints a line only when it fails; a summary is printed at the end.
#include "../src/core/Accounts.h"
#include "../src/core/Ingredient.h"
#include "../src/core/Matcher.h"
#include "../src/core/PantryPal.h"
#include "../src/core/Recipe.h"
#include "../src/core/Security.h"
#include "../src/core/StringUtils.h"
#include "../src/core/Techniques.h"
#include "../src/core/UserData.h"
#include "../src/web/Api.h"
#include "../src/web/DataSync.h"
#include "../src/web/Http.h"
#include "../src/web/Json.h"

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
    c.add({"salt", "staple", 3000, "1 kg", true, {"tuz"}});
    c.add({"vegetable oil", "staple", 22000, "1 l", true, {"oil"}});
    c.add({"egg", "egg", 18000, "10 pcs", false, {"eggs", "tuxum"}});
    c.add({"tomato", "vegetable", 14000, "1 kg", false, {"pomidor"}});
    c.add({"tomato paste", "sauce", 12000, "400 g", false, {}});
    c.add({"onion", "vegetable", 5000, "1 kg", false, {"piyoz"}});
    c.add({"green onion", "vegetable", 2000, "1 bunch", false, {"scallion"}});
    c.add({"chicken", "meat", 45000, "1 kg", false, {"tovuq"}});
    c.add({"cheese", "dairy", 25000, "300 g", false, {}});
    c.add({"chickpeas", "legume", 14000, "1 can", false, {}});
    c.add({"rice", "grain", 16000, "1 kg", false, {"guruch"}});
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

    CHECK(!c.add({"egg", "egg", 1, "", false, {}})); // duplicate rejected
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
    std::filesystem::remove_all(webDir);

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
    RecipeBook book;
    CHECK(book.loadFromFile(dataDir + "/recipes.txt", catalog, false));
    CHECK(book.errors().empty());
    for (const std::string& e : book.errors()) std::cout << "    " << e << "\n";
    CHECK(book.all().size() >= 40); // promised "40+ recipes" in the project plan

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
    CHECK(!again.deleteUserRecipe("te")); // built-in recipes are never deleted
    original.close();
    std::filesystem::remove_all(dir);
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

    CHECK_EQ(api.handle(req("GET", "/api/recipes")).status, 401); // must log in
    CHECK_EQ(api.handle(req("GET", "/api/health")).status, 200);

    // Sign up: every field is checked in C++.
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"password", "short"}, {"password2", "short"}})).status, 400);
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"password", "tomato2026"}, {"password2", "tomato2027"}})).status, 400);
    HttpResponse signup = api.handle(req("POST", "/api/auth/signup",
        {{"username", "Ali"}, {"displayName", "Ali"}, {"password", "tomato2026"}, {"password2", "tomato2026"}}));
    CHECK_EQ(signup.status, 201);
    std::string ali = tokenFrom(signup);
    CHECK_EQ(ali.size(), static_cast<size_t>(64));
    CHECK(signup.headers.at("Set-Cookie").find("HttpOnly") != std::string::npos);
    CHECK_EQ(api.handle(req("POST", "/api/auth/signup", {{"username", "ali"}, {"password", "tomato2026"}, {"password2", "tomato2026"}})).status, 409);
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

    // Blocking logs the user out at once.
    CHECK_EQ(api.handle(req("POST", "/api/admin/ban", {{"username", "ali"}, {"banned", "1"}}, boss)).status, 200);
    CHECK_EQ(api.handle(req("GET", "/api/recipes", {}, ali)).status, 401);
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

int main() {
    std::cout << "Running PantryPal tests...\n";
    testStringUtils();
    testDates();
    testResolver();
    testCatalogFile();
    testRecipeParsing();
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
    std::cout << "\n" << passed << " checks passed, " << failed << " failed.\n";
    return failed == 0 ? 0 : 1;
}
