// Api.cpp - every /api/... endpoint of the PantryPal website.
#include "Api.h"
#include "../core/StringUtils.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

// ---------------- small response helpers ----------------

HttpResponse jsonResponse(const JsonWriter& j, int status) {
    HttpResponse response;
    response.status = status;
    response.contentType = "application/json; charset=utf-8";
    response.body = j.str();
    response.headers["Cache-Control"] = "no-store";
    return response;
}

HttpResponse errorResponse(const std::string& message, int status) {
    JsonWriter j;
    j.beginObject().key("error").value(message).endObject();
    return jsonResponse(j, status);
}

HttpResponse okResponse(const std::string& message) {
    JsonWriter j;
    j.beginObject().key("ok").value(true).key("message").value(message).endObject();
    return jsonResponse(j);
}

// ---------------- class ----------------

Api::Api(PantryPalApp& app, const std::string& webRoot) : app_(app), webRoot_(webRoot) {
    std::srand(static_cast<unsigned>(std::time(nullptr)));
    googleVerifier_ = [this](const std::string& token, GoogleIdentity& who) {
        return verifyGoogleToken(token, googleClientId_, who);
    };
    indexMedia();
    setEmail("", "", ""); // no email service until main() sets one: emails go to outbox.txt
}

void Api::setEmail(const std::string& apiKey, const std::string& fromEmail, const std::string& fromName) {
    mailer_.configure(apiKey, fromEmail, fromName, stateFile("outbox.txt"));
}

// Lists web/media and <state>/uploads once. Before, every recipe card opened up to four files just to see
// whether a photo exists - about 200 file opens for the recipe list, slow on a hosting service's shared disk.
void Api::indexMedia() {
    namespace fs = std::filesystem;
    shippedMedia_.clear();
    uploadedMedia_.clear();
    std::error_code ec;
    fs::path shipped = fs::path(webRoot_) / "media";
    if (fs::is_directory(shipped, ec)) {
        for (auto it = fs::recursive_directory_iterator(shipped, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it->is_regular_file(ec)) shippedMedia_.insert(fs::relative(it->path(), shipped, ec).generic_string());
        }
    }
    fs::path uploads = fs::path(app_.stateDirectory()) / "uploads";
    if (fs::is_directory(uploads, ec)) {
        for (auto it = fs::recursive_directory_iterator(uploads, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it->is_regular_file(ec)) rememberUpload(fs::relative(it->path(), uploads, ec).generic_string());
        }
    }
}

// The version number in "?v=" is the file's change time, so a new upload of the same size still shows up.
void Api::rememberUpload(const std::string& relative) {
    std::error_code ec;
    auto changed = std::filesystem::last_write_time(app_.stateDirectory() + "/uploads/" + relative, ec);
    if (ec) {
        uploadedMedia_.erase(relative);
        return;
    }
    uploadedMedia_[relative] = static_cast<long long>(changed.time_since_epoch().count() % 1000000000000LL);
}

static std::string header(const HttpRequest& request, const std::string& name) {
    auto it = request.headers.find(name);
    return it == request.headers.end() ? "" : it->second;
}

HttpResponse Api::handle(const HttpRequest& original) {
    // HEAD = "GET, but send only the headers" (used by link checkers and uptime monitors).
    bool head = original.method == "HEAD";
    HttpRequest headAsGet;
    if (head) {
        headAsGet = original;
        headAsGet.method = "GET";
    }
    const HttpRequest& request = head ? headAsGet : original;

    HttpResponse response;
    if (!startsWith(request.path, "/api/")) {
        if (request.method != "GET") return errorResponse("Method not allowed", 405);
        std::string range = header(request, "range");
        std::string etag = header(request, "if-none-match");
        // Photos and videos uploaded on the admin page live in <state>/uploads and win over web/media.
        response.status = 404;
        if (startsWith(request.path, "/media/"))
            response = serveStaticFile(app_.stateDirectory() + "/uploads", request.path.substr(6), range, etag);
        if (response.status == 404) response = serveStaticFile(webRoot_, request.path, range, etag);
    } else {
        // Asking Google takes a moment: do it BEFORE taking the lock, so other visitors do not wait for it.
        GoogleIdentity who;
        std::string googleError;
        bool google = request.method == "POST" && request.path == "/api/auth/google";
        bool googleBack = request.method == "POST" && request.path == "/api/auth/google/callback";
        if (google) googleError = googleVerifier_(request.param("credential"), who);
        if (googleBack && request.param("id_token").size() > 0) googleError = googleVerifier_(request.param("id_token"), who);

        std::lock_guard<std::mutex> lock(mutex_);
        googleWho_ = who;
        googleError_ = googleError;
        response = dispatch(request);
        if (request.method == "POST" && response.status < 400 && onChange_) onChange_();
    }
    response.headOnly = head;
    return response;
}

// The visitor's network address. Behind Render's proxy the real one is the LAST entry of X-Forwarded-For
// (earlier entries can be typed in by the visitor, the last one is added by the proxy itself).
static std::string clientAddress(const HttpRequest& r) {
    auto it = r.headers.find("x-forwarded-for");
    if (it != r.headers.end() && !it->second.empty()) {
        std::string list = it->second;
        size_t comma = list.rfind(',');
        return trim(comma == std::string::npos ? list : list.substr(comma + 1));
    }
    return r.remoteAddress;
}

void Api::runLocked(const std::function<void()>& work) {
    std::lock_guard<std::mutex> lock(mutex_);
    work();
}

// Finds out who is asking, then sends the request to the right endpoint.
HttpResponse Api::dispatch(const HttpRequest& r) {
    const std::string& p = r.path;
    bool get = r.method == "GET";
    bool post = r.method == "POST";

    // Behind a hosting proxy (Render) the original protocol is in X-Forwarded-Proto.
    secureRequest_ = toLower(header(r, "x-forwarded-proto")) == "https";
    clientIp_ = clientAddress(r);
    std::string host = header(r, "x-forwarded-host");
    if (host.empty()) host = header(r, "host");
    requestSiteUrl_ = (secureRequest_ ? "https://" : "http://") + host;

    // A form on another website must not be able to act for a logged-in user (CSRF).
    // Browsers send "Origin" with every POST; it must be our own address.
    // The one exception is Google sending the visitor back after "Continue with Google" (it is checked
    // with a signed 'state' value instead, see authGoogleCallback).
    std::string origin = header(r, "origin");
    bool fromGoogle = p == "/api/auth/google/callback" && origin == "https://accounts.google.com";
    // ?lang=en wins over the header: the recipe editor always edits the English master text.
    lang_ = app_.translations.pick(r.param("lang").empty() ? header(r, "x-lang") : r.param("lang"));
    if (post && !origin.empty() && !fromGoogle) {
        size_t scheme = origin.find("://");
        std::string originHost = scheme == std::string::npos ? origin : origin.substr(scheme + 3);
        if (toLower(originHost) != toLower(host)) return errorResponse("Request from another website was blocked.", 403);
    }

    // Who is it? The session cookie leads to an account; blocked or deleted accounts are logged out.
    currentUser_.clear();
    currentToken_ = cookieValue(header(r, "cookie"), SESSION_COOKIE);
    Session* session = sessions_.find(currentToken_, nowSeconds());
    if (session != nullptr) {
        const Account* account = accounts_.find(session->username);
        if (account == nullptr || account->banned) {
            sessions_.remove(currentToken_);
            saveSessions();
        } else {
            currentUser_ = account->username;
        }
    }

    // Pages anyone may use.
    if (get && p == "/api/health") return okResponse("PantryPal is running.");
    if (get && p == "/api/auth/me") return authMe();
    if (post && p == "/api/auth/signup") return authSignup(r);
    if (post && p == "/api/auth/login") return authLogin(r);
    if (post && p == "/api/auth/logout") return authLogout();
    if (post && p == "/api/auth/google") return authGoogle();
    if (get && p == "/api/auth/google/start") return authGoogleStart();
    if (post && p == "/api/auth/google/callback") return authGoogleCallback(r);
    if (get && p == "/api/auth/verify") return authVerify(r);
    if (get && p == "/api/auth/unsubscribe") return authUnsubscribe(r);
    if (post && p == "/api/auth/forgot") return authForgot(r);
    if (post && p == "/api/auth/reset") return authReset(r);

    // Visitors without an account may look at the recipes (read only), so they can see what PantryPal does
    // before signing up. They get an empty "guest" pantry; nothing they do is saved.
    if (currentUser_.empty() && get &&
        (p == "/api/bootstrap" || p == "/api/recipes" || p == "/api/recipe" || p == "/api/random" ||
         p == "/api/community" || p == "/api/community/comments")) {
        app_.useUserFolder("guest");
        return route(r);
    }

    if (currentUser_.empty()) {
        JsonWriter j;
        j.beginObject().key("error").value("Please log in first.").key("needLogin").value(true).endObject();
        return jsonResponse(j, 401);
    }
    if (post && p == "/api/auth/password") return authPassword(r);
    if (me()->mustChangePassword) {
        JsonWriter j;
        j.beginObject().key("error").value("Please choose a new password first.").key("mustChangePassword").value(true).endObject();
        return jsonResponse(j, 403);
    }
    if (post && p == "/api/auth/profile") return authProfile(r);
    if (post && p == "/api/auth/mode") return authMode(r);
    if (post && p == "/api/auth/delete") return authDelete(r);
    if (post && p == "/api/auth/email") return authEmail(r);
    if (post && p == "/api/auth/email/resend") return authResendVerification();
    if (post && p == "/api/auth/newsletter") return authNewsletter(r);

    // From here on every pantry / favorites / shopping file belongs to the logged-in user.
    app_.useUserFolder("users/" + currentUser_);
    if (startsWith(p, "/api/admin/")) return adminRoute(r);
    return route(r);
}

HttpResponse Api::route(const HttpRequest& r) {
    const std::string& p = r.path;
    bool get = r.method == "GET";
    bool post = r.method == "POST";

    if (get && p == "/api/bootstrap") return bootstrap();
    if (get && p == "/api/summary") return summary();
    if (get && p == "/api/resolve") return resolve(r);

    if (get && p == "/api/pantry") return pantryList();
    if (post && p == "/api/pantry/add") return pantryAdd(r);
    if (post && p == "/api/pantry/remove") return pantryRemove(r);
    if (post && p == "/api/pantry/expiry") return pantryExpiry(r);
    if (post && p == "/api/pantry/clear") return pantryClear();

    if (get && p == "/api/recipes") return recipeList(r);
    if (get && p == "/api/recipe") return recipeDetail(r);
    if (get && p == "/api/random") return randomRecipe();
    if (post && p == "/api/recipes/create") return recipeCreate(r);
    if (post && p == "/api/recipes/delete") return recipeDelete(r);
    if (post && p == "/api/recipes/update") return recipeUpdate(r);
    if (post && p == "/api/recipes/rate") return recipeRate(r);

    if (get && p == "/api/favorites") return favoriteList();
    if (post && p == "/api/favorites/toggle") return favoriteToggle(r);

    if (get && p == "/api/shopping") return shoppingList();
    if (post && startsWith(p, "/api/shopping/")) return shoppingAction(r, p.substr(14));

    if (post && p == "/api/cooked") return cooked(r);
    if (get && p == "/api/history") return historyList();
    if (post && p == "/api/settings") return settingsUpdate(r);

    if (get && p == "/api/community") return communityList(r);
    if (get && p == "/api/community/comments") return communityComments(r);
    if (post && p == "/api/community/vote") return communityVote(r);
    if (post && p == "/api/community/comment") return communityComment(r);
    if (post && p == "/api/community/comment/delete") return communityDeleteComment(r);

    return errorResponse("Unknown API endpoint: " + r.method + " " + p, 404);
}

// ---------------- media (dish photos and step animations in web/media) ----------------

// 'relativePath' is "media/dishes/x.jpg" (inside the web folder).
bool Api::mediaExists(const std::string& relativePath) const {
    return startsWith(relativePath, "media/") && shippedMedia_.count(relativePath.substr(6)) > 0;
}

bool Api::isUploaded(const std::string& relative) const { return uploadedMedia_.count(relative) > 0; }

// "dishes/plov.jpg" -> the address the browser should load, or "" when there is no such file.
// An uploaded file gets "?v=<change time>" so the browser does not keep showing the old picture.
std::string Api::mediaUrl(const std::string& relative) const {
    auto upload = uploadedMedia_.find(relative);
    if (upload != uploadedMedia_.end()) return "/media/" + relative + "?v=" + std::to_string(upload->second);
    if (hiddenMedia_.count(relative)) return "";
    return mediaExists("media/" + relative) ? "/media/" + relative : "";
}

std::string Api::photoUrl(const std::string& recipeId) const {
    std::string url = mediaUrl("dishes/" + recipeId + ".jpg");
    return url.empty() ? mediaUrl("dishes/" + recipeId + ".png") : url;
}

// Real cooking clip for one step: media/videos/<recipe-id>/step-<N>.mp4 (N starts at 1).
// Uploaded clips may also be .webm/.mov/.mkv/.wmv (when the server had no ffmpeg to convert them).
// Only some steps have a clip, so we check the disk; the page falls back to the SVG animation.
std::string Api::stepVideoUrl(const std::string& recipeId, int stepNumber) const {
    std::string stem = "videos/" + recipeId + "/step-" + std::to_string(stepNumber) + ".";
    // An upload wins over a shipped clip, even when the shipped one is .mp4 and the upload is .webm.
    for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
        if (isUploaded(stem + ext)) return mediaUrl(stem + ext);
    }
    for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
        std::string url = mediaUrl(stem + ext);
        if (!url.empty()) return url;
    }
    return "";
}

bool Api::stepVideoUploaded(const std::string& recipeId, int stepNumber) const {
    for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
        if (isUploaded("videos/" + recipeId + "/step-" + std::to_string(stepNumber) + "." + ext)) return true;
    }
    return false;
}

void Api::saveHiddenMedia() const {
    std::ofstream file(app_.stateDirectory() + "/hidden_media.txt");
    file << "# Shipped photos/videos removed on the admin page (paths inside web/media)\n";
    for (const std::string& path : hiddenMedia_) file << path << "\n";
}

std::string Api::displayNameOf(const std::string& username) const {
    const Account* account = accounts_.find(username);
    return account ? account->displayName : username;
}

// ---------------- JSON writers ----------------

void Api::writeRecipeSummary(JsonWriter& j, const MatchResult& m) {
    const Recipe& r = *m.recipe;
    j.beginObject();
    j.key("id").value(r.id);
    j.key("name").value(app_.translations.recipeName(lang_, r.id, r.name));
    j.key("icon").value(r.icon);
    j.key("hidden").value(r.hidden); // only staff ever get hidden recipes
    j.key("photo").value(photoUrl(r.id));
    j.key("cuisine").value(r.cuisine);
    j.key("description").value(app_.translations.recipeDescription(lang_, r.id, r.description));
    j.key("video").value(r.videoUrl); // YouTube link, "" if none
    j.key("minutes").value(r.minutes);
    j.key("servings").value(r.servings);
    j.key("difficulty").value(r.difficulty);
    j.key("diet").value(m.diet);
    j.key("equipment").stringArray(r.equipment);
    j.key("tags").stringArray(r.tags);
    j.key("userCreated").value(r.userCreated);
    j.key("author").value(r.author);
    j.key("authorName").value(r.author.empty() ? "" : displayNameOf(r.author));
    j.key("mine").value(!r.author.empty() && r.author == currentUser_);
    // JSON writer has no decimals, so 4.3 stars is sent as 43 tenths.
    j.key("ratingTenths").value(static_cast<int>(app_.ratings.average(r.id) * 10 + 0.5));
    j.key("ratingCount").value(app_.ratings.count(r.id));
    j.key("myRating").value(app_.ratings.ratingOf(r.id, currentUser_));
    j.key("favorite").value(app_.favorites.contains(r.id));
    j.key("likes").value(app_.community.likes(r.id));
    j.key("dislikes").value(app_.community.dislikes(r.id));
    j.key("myVote").value(app_.community.voteOf(r.id, currentUser_));
    j.key("comments").value(app_.community.commentCount(r.id));
    j.key("created").value(r.created);
    j.key("missing").stringArray(m.missing);
    std::vector<std::string> missingLabels;
    for (const std::string& name : m.missing) missingLabels.push_back(label(name));
    j.key("missingLabels").stringArray(missingLabels);
    j.key("missingCost").value(m.missingCost);
    j.key("requiredCount").value(m.requiredCount);
    j.key("haveCount").value(m.haveCount);
    j.key("percent").value(m.percent);
    j.key("expiringUsed").value(m.expiringUsed);
    j.key("ready").value(m.missing.empty());
    j.endObject();
}

void Api::writePantry(JsonWriter& j) {
    std::string today = app_.today();
    j.beginArray();
    for (const PantryItem& item : app_.pantry.items()) {
        const Ingredient* info = app_.catalog.find(item.name);
        j.beginObject();
        j.key("name").value(item.name);
        j.key("label").value(label(item.name));
        j.key("category").value(info ? info->category : "other");
        j.key("expiry").value(item.expiry);
        j.key("added").value(item.added);
        j.key("daysLeft");
        if (item.expiry.empty()) j.null();
        else j.value(daysBetween(today, item.expiry));
        j.endObject();
    }
    j.endArray();
}

void Api::writeSettings(JsonWriter& j) {
    const Settings& s = app_.settings;
    j.beginObject();
    j.key("assumeStaples").value(s.assumeStaples);
    j.key("maxMissing").value(s.maxMissing);
    j.key("maxMinutes").value(s.maxMinutes);
    j.key("diet").value(s.diet);
    j.key("maxBudget").value(s.maxBudget);
    j.key("equipment").stringArray(s.equipment);
    j.endObject();
}

void Api::writeShopping(JsonWriter& j) {
    j.beginObject();
    j.key("items").beginArray();
    for (const ShoppingItem& item : app_.shopping.items()) {
        const Ingredient* info = app_.catalog.find(item.name);
        j.beginObject();
        j.key("name").value(item.name);
        j.key("label").value(label(item.name));
        j.key("forRecipe").value(item.forRecipe);
        j.key("checked").value(item.checked);
        j.key("known").value(info != nullptr);
        j.key("category").value(info ? info->category : "other");
        j.key("price").value(info ? info->priceUzs : 0);
        j.key("buyUnit").value(info ? info->buyUnit : "");
        j.endObject();
    }
    j.endArray();
    j.key("total").value(app_.shoppingTotal(false));
    j.key("remaining").value(app_.shoppingTotal(true));
    j.endObject();
}

void Api::writeStats(JsonWriter& j) {
    CookingStats s = app_.stats();
    const Recipe* top = app_.recipes.find(s.favoriteRecipeId);
    j.beginObject();
    j.key("totalCooked").value(s.totalCooked);
    j.key("cookedThisWeek").value(s.cookedThisWeek);
    j.key("distinctRecipes").value(s.distinctRecipes);
    j.key("rescuedItems").value(s.rescuedItems);
    j.key("estimatedSavings").value(s.estimatedSavings);
    j.key("streakDays").value(s.streakDays);
    j.key("topRecipe").value(top ? app_.translations.recipeName(lang_, top->id, top->name) : "");
    j.key("topRecipeCount").value(s.favoriteRecipeCount);
    j.key("last7Days").beginArray();
    for (int i = 0; i < 7; i++) {
        j.beginObject();
        j.key("date").value(addDays(app_.today(), i - 6));
        j.key("count").value(s.last7Days[i]);
        j.endObject();
    }
    j.endArray();
    j.endObject();
}

// ---------------- general ----------------

HttpResponse Api::bootstrap() {
    JsonWriter j;
    j.beginObject();
    j.key("today").value(app_.today());
    j.key("recipeCount").value(app_.visibleRecipeCount());
    j.key("categories").stringArray(app_.catalog.categories());
    j.key("catalog").beginArray();
    for (const Ingredient& ingredient : app_.catalog.all()) {
        j.beginObject();
        j.key("name").value(ingredient.name);
        j.key("label").value(label(ingredient.name));
        j.key("category").value(ingredient.category);
        j.key("staple").value(ingredient.staple);
        j.key("price").value(ingredient.priceUzs);
        j.key("unit").value(ingredient.buyUnit);
        j.key("aliases").stringArray(ingredient.aliases);
        j.key("icon").value(ingredient.icon);
        j.endObject();
    }
    j.endArray();
    // Group emojis chosen on the admin page (the website has a default emoji for the usual groups).
    j.key("groupIcons").beginObject();
    for (const auto& entry : app_.groupIcons()) j.key(entry.first).value(entry.second);
    j.endObject();
    j.key("settings");
    writeSettings(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::summary() {
    MatchQuery query;
    query.filters = app_.settings;
    std::vector<MatchResult> matches = app_.findRecipes(query);
    int ready = 0;
    for (const MatchResult& m : matches) {
        if (m.missing.empty()) ready++;
    }

    JsonWriter j;
    j.beginObject();
    j.key("today").value(app_.today());
    j.key("pantryCount").value(static_cast<int>(app_.pantry.size()));
    j.key("shoppingCount").value(static_cast<int>(app_.shopping.items().size()));
    j.key("favoritesCount").value(static_cast<int>(app_.favorites.ids().size()));
    j.key("readyCount").value(ready);
    j.key("almostCount").value(static_cast<int>(matches.size()) - ready);
    j.key("expiring").beginArray();
    for (const PantryItem& item : app_.pantry.expiringWithin(EXPIRING_SOON_DAYS, app_.today())) {
        j.beginObject();
        j.key("name").value(item.name);
        j.key("label").value(label(item.name));
        j.key("expiry").value(item.expiry);
        j.key("daysLeft").value(daysBetween(app_.today(), item.expiry));
        j.endObject();
    }
    j.endArray();
    j.key("top").beginArray();
    for (size_t i = 0; i < matches.size() && i < 4; i++) writeRecipeSummary(j, matches[i]);
    j.endArray();
    j.key("stats");
    writeStats(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::resolve(const HttpRequest& request) {
    ResolveResult result = app_.catalog.resolve(request.param("q"));
    JsonWriter j;
    j.beginObject();
    j.key("status").value(resolveStatusName(result.status));
    j.key("input").value(result.input);
    j.key("match").value(result.match);
    j.key("suggestions").stringArray(result.suggestions);
    j.endObject();
    return jsonResponse(j);
}

// ---------------- pantry ----------------

HttpResponse Api::pantryList() {
    JsonWriter j;
    j.beginObject().key("items");
    writePantry(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::pantryAdd(const HttpRequest& request) {
    std::string expiry = trim(request.param("expiry"));
    if (!expiry.empty() && !isValidDate(expiry)) return errorResponse("Expiry date must look like 2026-12-31.");

    ResolveResult result = app_.catalog.resolve(request.param("name"));
    bool added = false;
    std::string message;
    switch (result.status) {
        case ResolveStatus::Empty:
            return errorResponse("Please type an ingredient name.");
        case ResolveStatus::Exact:
        case ResolveStatus::Corrected:
            added = app_.pantry.add(result.match, expiry, app_.today());
            if (result.status == ResolveStatus::Corrected)
                message = "We understood \"" + result.input + "\" as " + result.match + ".";
            else
                message = added ? "Added " + result.match + "." : result.match + " is already in your pantry.";
            if (!added && !expiry.empty()) message += " Expiry date updated.";
            app_.savePantry();
            break;
        case ResolveStatus::Suggestions:
            message = "Did you mean one of these?";
            break;
        case ResolveStatus::Unknown:
            message = "Sorry, we don't know \"" + result.input + "\" yet.";
            break;
    }

    JsonWriter j;
    j.beginObject();
    j.key("status").value(resolveStatusName(result.status));
    j.key("match").value(result.match);
    j.key("added").value(added);
    j.key("message").value(message);
    j.key("suggestions").stringArray(result.suggestions);
    j.key("items");
    writePantry(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::pantryRemove(const HttpRequest& request) {
    if (!app_.pantry.remove(normalizeName(request.param("name")))) return errorResponse("That item is not in your pantry.");
    app_.savePantry();
    return pantryList();
}

HttpResponse Api::pantryExpiry(const HttpRequest& request) {
    std::string expiry = trim(request.param("expiry"));
    if (!expiry.empty() && !isValidDate(expiry)) return errorResponse("Expiry date must look like 2026-12-31.");
    if (!app_.pantry.setExpiry(normalizeName(request.param("name")), expiry))
        return errorResponse("That item is not in your pantry.");
    app_.savePantry();
    return pantryList();
}

HttpResponse Api::pantryClear() {
    app_.pantry.clear();
    app_.savePantry();
    return pantryList();
}

// ---------------- recipes ----------------

HttpResponse Api::recipeList(const HttpRequest& request) {
    MatchQuery query;
    query.filters = app_.settings;
    query.search = request.param("search");
    query.browseAll = request.param("browse") == "1";
    query.includeHidden = canSeeHidden();
    std::vector<MatchResult> matches = app_.findRecipes(query);
    // In Russian or Uzbek people search with Russian or Uzbek names, which the matcher (English data)
    // does not know. Those recipes are added from a second search without the search word.
    if (lang_ != "en" && !trim(query.search).empty()) {
        std::string wanted = normalizeName(query.search);
        MatchQuery everything = query;
        everything.search.clear();
        for (const MatchResult& m : app_.findRecipes(everything)) {
            std::string name = normalizeName(app_.translations.recipeName(lang_, m.recipe->id, m.recipe->name));
            bool already = false;
            for (const MatchResult& have : matches) already = already || have.recipe == m.recipe;
            if (!already && name.find(wanted) != std::string::npos) matches.push_back(m);
        }
    }

    JsonWriter j;
    j.beginObject();
    j.key("count").value(static_cast<int>(matches.size()));
    j.key("total").value(canSeeHidden() ? static_cast<int>(app_.recipes.all().size()) : app_.visibleRecipeCount());
    j.key("recipes").beginArray();
    for (const MatchResult& m : matches) writeRecipeSummary(j, m);
    j.endArray();
    j.endObject();
    return jsonResponse(j);
}

bool Api::canSeeHidden() {
    return can(Perm::EditRecipes) || can(Perm::EditMedia) || can(Perm::ModerateRecipes);
}

const Recipe* Api::visibleRecipe(const std::string& id) {
    const Recipe* recipe = app_.recipes.find(id);
    if (recipe != nullptr && recipe->hidden && !canSeeHidden()) return nullptr; // looks like "not found"
    return recipe;
}

HttpResponse Api::recipeDetail(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    MatchResult m = app_.evaluate(*recipe);

    JsonWriter j;
    j.beginObject();
    j.key("recipe");
    writeRecipeSummary(j, m);
    j.key("ingredients").beginArray();
    for (const IngredientCheck& check : m.checks) {
        j.beginObject();
        j.key("name").value(check.name);
        j.key("label").value(label(check.name));
        j.key("amount").value(app_.translations.amount(lang_, check.amount));
        j.key("state").value(itemStateName(check.state));
        j.key("expiringSoon").value(check.expiringSoon);
        j.key("price").value(check.price);
        j.key("onShoppingList").value(app_.shopping.contains(check.name));
        j.key("optional").value(check.state == ItemState::OptionalHave || check.state == ItemState::OptionalMissing);
        j.endObject();
    }
    j.endArray();
    j.key("steps").beginArray();
    std::vector<std::string> englishSteps;
    for (const Step& step : recipe->steps) englishSteps.push_back(step.text);
    std::vector<std::string> stepTexts = app_.translations.steps(lang_, recipe->id, englishSteps);
    int stepNumber = 0;
    for (const Step& step : recipe->steps) {
        stepNumber++;
        j.beginObject().key("text").value(stepTexts[static_cast<size_t>(stepNumber - 1)]).key("timerSeconds").value(step.timerSeconds);
        j.key("english").value(step.text); // the recipe editor always edits the English text
        j.key("video").value(stepVideoUrl(recipe->id, stepNumber)); // "" = no clip, use the animation
        j.key("videoUploaded").value(stepVideoUploaded(recipe->id, stepNumber));
        // A clip removed from the shipped files can be brought back on the edit page.
        bool videoHidden = false;
        for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
            if (hiddenMedia_.count("videos/" + recipe->id + "/step-" + std::to_string(stepNumber) + "." + ext))
                videoHidden = true;
        }
        j.key("videoHidden").value(videoHidden);
        // Staff can turn the drawn animations of a step off (a wrong picture is worse than none).
        bool animationOff = hiddenMedia_.count(stepAnimationMarker(recipe->id, stepNumber)) > 0;
        j.key("animationOff").value(animationOff);
        // Step animations chosen by the C++ technique matcher (only files that really exist on disk).
        j.key("animations").beginArray();
        for (const Technique* t : app_.techniques.forStep(step.text, recipe->equipment)) {
            if (animationOff) break;
            std::string file = "media/steps/" + t->animationFile;
            if (!mediaExists(file)) continue;
            j.beginObject().key("id").value(t->id).key("title").value(t->title).key("src").value("/" + file).endObject();
        }
        j.endArray();
        // How many animations the matcher would pick, so the editor knows if "turn on" changes anything.
        int possible = 0;
        for (const Technique* t : app_.techniques.forStep(step.text, recipe->equipment)) {
            if (mediaExists("media/steps/" + t->animationFile)) possible++;
        }
        j.key("animationsAvailable").value(possible);
        j.endObject();
    }
    j.endArray();
    int timesCooked = 0;
    for (const CookedEntry& e : app_.history.entries()) {
        if (e.recipeId == recipe->id) timesCooked++;
    }
    j.key("timesCooked").value(timesCooked);
    j.key("canEdit").value(canEditRecipe(*recipe));
    j.key("canDelete").value(canDeleteRecipe(*recipe));
    j.key("canEditMedia").value(can(Perm::EditMedia));
    j.key("edited").value(app_.isEdited(recipe->id));
    j.key("canHide").value(can(Perm::ModerateRecipes));
    j.key("cuisine").value(recipe->cuisine);
    j.endObject();
    return jsonResponse(j);
}

// Authors may change their own recipes; staff with "edit recipes" may change every recipe.
bool Api::canEditRecipe(const Recipe& recipe) {
    if (recipe.userCreated && !recipe.author.empty() && recipe.author == currentUser_) return true;
    return can(Perm::EditRecipes);
}

// Authors may delete their own recipes; the owner and moderators with "delete recipes" may delete
// every recipe, built-in ones included.
bool Api::canDeleteRecipe(const Recipe& recipe) {
    if (recipe.userCreated && !recipe.author.empty() && recipe.author == currentUser_) return true;
    return can(Perm::ModerateRecipes);
}

HttpResponse Api::randomRecipe() {
    MatchQuery query;
    query.filters = app_.settings; // "Surprise me" only picks recipes everyone can see
    std::vector<MatchResult> matches = app_.findRecipes(query);
    std::vector<const MatchResult*> ready;
    for (const MatchResult& m : matches) {
        if (m.missing.empty()) ready.push_back(&m);
    }
    const MatchResult* pick = nullptr;
    if (!ready.empty()) pick = ready[static_cast<size_t>(std::rand()) % ready.size()];
    else if (!matches.empty()) pick = &matches[static_cast<size_t>(std::rand()) % matches.size()];
    if (pick == nullptr) return errorResponse("No recipes match your pantry and filters yet.", 404);

    JsonWriter j;
    j.beginObject().key("id").value(pick->recipe->id).endObject();
    return jsonResponse(j);
}

// Reads every recipe field from the form. Used for new recipes and for edits.
void Api::readRecipeForm(const HttpRequest& request, Recipe& recipe, std::vector<std::string>& problems) {
    recipe.ingredients.clear();
    recipe.steps.clear();
    recipe.name = trim(request.param("name"));
    recipe.videoUrl = trim(request.param("video"));
    recipe.icon = trim(request.param("icon", "🍽️"));
    if (recipe.icon.empty() || recipe.icon.size() > 16) recipe.icon = "🍽️";
    recipe.cuisine = trim(request.param("cuisine", "Homemade"));
    if (recipe.cuisine.empty()) recipe.cuisine = "Homemade";
    recipe.description = trim(request.param("description"));
    recipe.difficulty = trim(request.param("difficulty", "Easy"));
    if (!parseInt(request.param("minutes"), recipe.minutes)) problems.push_back("Cooking time must be a whole number.");
    if (!parseInt(request.param("servings", "1"), recipe.servings)) problems.push_back("Servings must be a whole number.");
    recipe.equipment = split(toLower(request.param("equipment", "stove")), ',');
    recipe.tags = split(toLower(request.param("tags")), ',');
    if (recipe.description.size() > 300) problems.push_back("Description is too long (max 300 characters).");

    // Ingredients come as lines: "name | amount". Lines starting with '?' are optional.
    for (const std::string& rawLine : split(request.param("ingredients"), '\n')) {
        std::string line = trim(rawLine);
        RecipeIngredient item;
        if (!line.empty() && line[0] == '?') {
            item.optional = true;
            line = trim(line.substr(1));
        }
        size_t bar = line.find('|');
        std::string name = trim(line.substr(0, bar));
        if (bar != std::string::npos) item.amount = trim(line.substr(bar + 1));
        ResolveResult resolved = app_.catalog.resolve(name);
        if (resolved.status == ResolveStatus::Exact || resolved.status == ResolveStatus::Corrected) {
            item.name = resolved.match;
            recipe.ingredients.push_back(item);
        } else if (resolved.status == ResolveStatus::Suggestions) {
            problems.push_back("Unknown ingredient '" + name + "'. Did you mean: " + join(resolved.suggestions, ", ") + "?");
        } else if (resolved.status == ResolveStatus::Unknown) {
            problems.push_back("Unknown ingredient '" + name + "'.");
        }
    }
    // Steps come as lines: "text | timer" (timer: 5 = minutes, 45s = seconds, 1:30).
    for (const std::string& rawLine : split(request.param("steps"), '\n')) {
        Step step;
        size_t bar = rawLine.rfind('|');
        step.text = trim(rawLine.substr(0, bar));
        if (bar != std::string::npos && !parseTimer(rawLine.substr(bar + 1), step.timerSeconds)) {
            problems.push_back("Timer for step \"" + step.text + "\" must be minutes (5), seconds (45s) or m:ss (1:30).");
        }
        recipe.steps.push_back(step);
    }
    if (recipe.steps.size() > 40) problems.push_back("A recipe can have at most 40 steps.");
    if (recipe.ingredients.size() > 40) problems.push_back("A recipe can have at most 40 ingredients.");
}

HttpResponse Api::recipeCreate(const HttpRequest& request) {
    Recipe recipe;
    std::vector<std::string> problems;
    recipe.userCreated = true;
    recipe.author = currentUser_;
    recipe.created = app_.today(); // new community recipes get a "fresh" bonus in the ranking
    readRecipeForm(request, recipe, problems);

    // A unique id: my-soup, my-soup-2, ...
    std::string baseId = makeRecipeId(recipe.name);
    recipe.id = baseId;
    for (int n = 2; app_.recipes.find(recipe.id) != nullptr; n++) recipe.id = baseId + "-" + std::to_string(n);

    // Report every problem at once (parsing problems + the core's own validation).
    for (const std::string& p : validateRecipe(recipe, app_.catalog)) {
        if (std::find(problems.begin(), problems.end(), p) == problems.end()) problems.push_back(p);
    }
    if (problems.empty()) problems = app_.recipes.add(recipe, app_.catalog);
    if (!problems.empty()) {
        JsonWriter j;
        j.beginObject().key("ok").value(false).key("errors").stringArray(problems).endObject();
        return jsonResponse(j, 400);
    }
    app_.saveUserRecipes();
    audit_.add(currentUser_, "add-recipe", recipe.name);
    JsonWriter j;
    j.beginObject().key("ok").value(true).key("id").value(recipe.id).endObject();
    return jsonResponse(j, 201);
}

HttpResponse Api::recipeUpdate(const HttpRequest& request) {
    const Recipe* existing = visibleRecipe(request.param("id"));
    if (existing == nullptr) return errorResponse("Recipe not found.", 404);
    if (!canEditRecipe(*existing)) return errorResponse("You may not change this recipe.", 403);

    Recipe recipe = *existing; // keeps the id, author and "user created"
    std::vector<std::string> problems;
    readRecipeForm(request, recipe, problems);
    for (const std::string& p : validateRecipe(recipe, app_.catalog)) {
        if (std::find(problems.begin(), problems.end(), p) == problems.end()) problems.push_back(p);
    }
    if (problems.empty()) problems = app_.updateRecipe(recipe);
    if (!problems.empty()) {
        JsonWriter j;
        j.beginObject().key("ok").value(false).key("errors").stringArray(problems).endObject();
        return jsonResponse(j, 400);
    }
    audit_.add(currentUser_, "edit-recipe", recipe.name + " (" + recipe.id + ")");
    JsonWriter j;
    j.beginObject().key("ok").value(true).key("id").value(recipe.id).endObject();
    return jsonResponse(j);
}

HttpResponse Api::recipeDelete(const HttpRequest& request) {
    std::string id = request.param("id");
    const Recipe* recipe = visibleRecipe(id);
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    if (!canDeleteRecipe(*recipe)) return errorResponse("Only your own recipes can be deleted.", 403);
    std::string name = recipe->name;
    bool builtIn = !recipe->userCreated;
    if (!app_.deleteRecipe(id)) return errorResponse("Recipe could not be deleted.", 500);
    audit_.add(currentUser_, "delete-recipe", name + " (" + id + ")" + (builtIn ? " [built-in]" : ""));
    return okResponse("Recipe deleted.");
}

HttpResponse Api::recipeRate(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    int stars = 0;
    if (!parseInt(request.param("stars"), stars) || stars < 1 || stars > 5) return errorResponse("Stars must be 1 to 5.");
    app_.ratings.rate(recipe->id, currentUser_, stars);
    app_.saveRatings();
    JsonWriter j;
    j.beginObject();
    j.key("myRating").value(stars);
    j.key("ratingTenths").value(static_cast<int>(app_.ratings.average(recipe->id) * 10 + 0.5));
    j.key("ratingCount").value(app_.ratings.count(recipe->id));
    j.endObject();
    return jsonResponse(j);
}

// ---------------- favorites ----------------

HttpResponse Api::favoriteToggle(const HttpRequest& request) {
    std::string id = request.param("id");
    if (visibleRecipe(id) == nullptr) return errorResponse("Recipe not found.", 404);
    bool nowFavorite = app_.favorites.toggle(id);
    app_.saveFavorites();
    JsonWriter j;
    j.beginObject().key("favorite").value(nowFavorite).endObject();
    return jsonResponse(j);
}

HttpResponse Api::favoriteList() {
    JsonWriter j;
    j.beginObject().key("recipes").beginArray();
    for (const std::string& id : app_.favorites.ids()) {
        const Recipe* recipe = visibleRecipe(id);
        if (recipe != nullptr) writeRecipeSummary(j, app_.evaluate(*recipe));
    }
    j.endArray().endObject();
    return jsonResponse(j);
}

// ---------------- shopping list ----------------

HttpResponse Api::shoppingList() {
    JsonWriter j;
    writeShopping(j);
    return jsonResponse(j);
}

HttpResponse Api::shoppingAction(const HttpRequest& request, const std::string& action) {
    std::string message;
    if (action == "add") {
        ResolveResult resolved = app_.catalog.resolve(request.param("name"));
        if (resolved.status == ResolveStatus::Empty) return errorResponse("Please type an item.");
        // Known ingredients use their proper name; anything else (e.g. "dish soap") is kept as typed.
        std::string name = (resolved.status == ResolveStatus::Exact || resolved.status == ResolveStatus::Corrected)
                               ? resolved.match
                               : resolved.input;
        if (name.size() > 60) return errorResponse("Item name is too long.");
        message = app_.shopping.add(name, "") ? "Added " + name + "." : name + " is already on the list.";
    } else if (action == "addMissing") {
        const Recipe* recipe = visibleRecipe(request.param("id"));
        if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
        int added = app_.addMissingToShopping(*recipe);
        message = added == 0 ? "Nothing new to buy for this recipe." : "Added " + std::to_string(added) + " item(s) to your shopping list.";
    } else if (action == "toggle") {
        if (!app_.shopping.toggle(request.param("name"))) return errorResponse("Item not found.");
    } else if (action == "remove") {
        if (!app_.shopping.remove(request.param("name"))) return errorResponse("Item not found.");
    } else if (action == "clearChecked") {
        message = "Removed " + std::to_string(app_.shopping.clearChecked()) + " item(s).";
    } else if (action == "moveToPantry") {
        int moved = app_.moveCheckedToPantry();
        app_.savePantry();
        message = "Moved " + std::to_string(moved) + " bought item(s) to your pantry.";
    } else if (action == "clear") {
        app_.shopping.clear();
        message = "Shopping list cleared.";
    } else {
        return errorResponse("Unknown shopping action.", 404);
    }
    app_.saveShopping();

    JsonWriter j;
    j.beginObject().key("message").value(message).key("list");
    writeShopping(j);
    j.endObject();
    return jsonResponse(j);
}

// ---------------- history and settings ----------------

HttpResponse Api::cooked(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    bool useIngredients = request.param("useIngredients") == "1";
    CookedEntry entry = app_.markCooked(*recipe, useIngredients);
    app_.saveHistory();
    if (useIngredients) app_.savePantry();

    std::string message = "Enjoy your " + recipe->name + "!";
    if (entry.rescued > 0) message += " You rescued " + std::to_string(entry.rescued) + " item(s) that were about to expire.";
    return okResponse(message);
}

HttpResponse Api::historyList() {
    JsonWriter j;
    j.beginObject();
    j.key("entries").beginArray();
    const std::vector<CookedEntry>& entries = app_.history.entries();
    for (size_t i = entries.size(); i-- > 0;) { // newest first
        const Recipe* recipe = app_.recipes.find(entries[i].recipeId);
        j.beginObject();
        j.key("date").value(entries[i].date);
        j.key("recipeId").value(entries[i].recipeId);
        j.key("name").value(recipe ? recipe->name : entries[i].recipeId + " (deleted)");
        j.key("icon").value(recipe ? recipe->icon : "🍽️");
        j.key("exists").value(recipe != nullptr);
        j.key("rescued").value(entries[i].rescued);
        j.endObject();
    }
    j.endArray();
    j.key("stats");
    writeStats(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::settingsUpdate(const HttpRequest& request) {
    Settings s = app_.settings; // change a copy; only save if everything is valid
    int number = 0;
    if (request.form.count("assumeStaples")) s.assumeStaples = request.param("assumeStaples") == "1";
    if (request.form.count("maxMissing")) {
        if (!parseInt(request.param("maxMissing"), number) || number < 0 || number > 3)
            return errorResponse("Missing ingredients must be 0 to 3.");
        s.maxMissing = number;
    }
    if (request.form.count("maxMinutes")) {
        if (!parseInt(request.param("maxMinutes"), number) || number < 0 || number > 1440)
            return errorResponse("Time limit must be 0 to 1440 minutes.");
        s.maxMinutes = number;
    }
    if (request.form.count("diet")) {
        std::string diet = request.param("diet");
        if (diet != "any" && diet != "vegetarian" && diet != "vegan") return errorResponse("Unknown diet.");
        s.diet = diet;
    }
    if (request.form.count("maxBudget")) {
        if (!parseInt(request.param("maxBudget"), number) || number < 0 || number > 10000000)
            return errorResponse("Budget must be a positive whole number.");
        s.maxBudget = number;
    }
    if (request.form.count("equipment")) {
        std::vector<std::string> tools = split(toLower(request.param("equipment")), ',');
        for (const std::string& tool : tools) {
            if (tool != "stove" && tool != "oven" && tool != "microwave" && tool != "kettle")
                return errorResponse("Unknown equipment: " + tool);
        }
        s.equipment = tools;
    }
    app_.settings = s;
    app_.saveSettings();
    JsonWriter j;
    writeSettings(j);
    return jsonResponse(j);
}
