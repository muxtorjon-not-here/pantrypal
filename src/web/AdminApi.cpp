// AdminApi.cpp - sign up, log in, user/owner mode and every admin endpoint (/api/admin/...).
// Every permission check is done here in C++: the browser hides buttons, but the server decides.
#include "../core/Security.h"
#include "../core/StringUtils.h"
#include "Api.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

// ---------------- setup ----------------

std::string Api::stateFile(const std::string& name) const { return app_.stateDirectory() + "/" + name; }
void Api::saveAccounts() { accounts_.save(stateFile("accounts.txt")); }
void Api::saveSessions() { sessions_.save(stateFile("sessions.txt")); }
void Api::saveSite() { site_.save(stateFile("site.txt")); }

void Api::loadAccounts(std::vector<std::string>& messages) {
    std::error_code ignored;
    fs::create_directories(app_.stateDirectory() + "/users", ignored);
    accounts_.load(stateFile("accounts.txt"));
    sessions_.load(stateFile("sessions.txt"));
    sessions_.removeExpired(nowSeconds());
    site_.load(stateFile("site.txt"));
    audit_.setFile(stateFile("audit.txt"));
    audit_.load();
    std::ifstream hidden(stateFile("hidden_media.txt"));
    std::string line;
    while (std::getline(hidden, line)) {
        line = trim(line);
        if (!line.empty() && line[0] != '#' && line.find("..") == std::string::npos) hiddenMedia_.insert(line);
    }
    messages.push_back("Accounts: " + std::to_string(accounts_.all().size()) + ", active sessions: " +
                       std::to_string(sessions_.size()));
}

// Copies the files of the old one-person version (data/pantry.txt ...) into the owner's folder,
// so the owner keeps the pantry they had before accounts existed.
static void moveOldUserFiles(const std::string& stateDir, const std::string& username) {
    std::string target = stateDir + "/users/" + username;
    std::error_code ec;
    fs::create_directories(target, ec);
    for (const char* name : {"pantry.txt", "favorites.txt", "shopping.txt", "history.txt", "settings.txt"}) {
        std::string from = stateDir + "/" + name;
        std::string to = target + "/" + name;
        if (fs::exists(from, ec) && !fs::exists(to, ec)) fs::copy_file(from, to, ec);
    }
}

// A password that passes checkPassword: random hex, plus a letter and a digit to be sure.
static std::string temporaryPassword() { return "pp" + randomHex(5) + "7"; }

std::string Api::ensureOwner(const std::string& rawUsername, const std::string& password, bool resetPassword) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Forgotten owner password: whoever controls the server settings may set a new one at start-up.
    if (Account* owner = const_cast<Account*>(accounts_.owner())) {
        if (!resetPassword) return "";
        if (password.empty()) return "PANTRYPAL_OWNER_RESET is set but PANTRYPAL_OWNER_PASSWORD is empty: nothing changed.";
        std::string problem = checkPassword(password, owner->username);
        if (!problem.empty()) return "Owner password NOT reset: " + problem + " Change PANTRYPAL_OWNER_PASSWORD.";
        accounts_.setPassword(*owner, password);
        owner->mustChangePassword = false;
        owner->banned = false;
        sessions_.removeUser(owner->username);
        loginGuard_.recordSuccess(owner->username);
        saveAccounts();
        saveSessions();
        audit_.add("server", "reset-password", owner->username + " (PANTRYPAL_OWNER_RESET)");
        return "Owner password of '" + owner->username + "' was reset from PANTRYPAL_OWNER_PASSWORD. "
               "Remove PANTRYPAL_OWNER_RESET now, or it is reset again at every start.";
    }
    std::string username = normalizeUsername(rawUsername.empty() ? "owner" : rawUsername);

    // An existing account with that name becomes the owner (e.g. after the owner account was lost).
    if (Account* existing = accounts_.find(username)) {
        existing->role = Role::Owner;
        saveAccounts();
        audit_.add("server", "role", username + " -> owner");
        return "Account '" + username + "' is now the owner.";
    }
    bool generated = password.empty();
    std::string chosen = generated ? temporaryPassword() : password;
    std::string problem = accounts_.create(username, "Owner", chosen, Role::Owner, app_.today());
    if (!problem.empty()) {
        return "ERROR: could not create the owner account '" + username + "': " + problem +
               (generated ? "" : " Change PANTRYPAL_OWNER_PASSWORD and restart. Nobody can log in as owner until then.");
    }
    accounts_.find(username)->mustChangePassword = generated;
    saveAccounts();
    moveOldUserFiles(app_.stateDirectory(), username);
    audit_.add("server", "create-owner", username);
    if (!generated) return "Owner account '" + username + "' created with the password from PANTRYPAL_OWNER_PASSWORD.";

    std::ofstream file(stateFile("owner_password.txt"));
    file << "PantryPal owner account\nusername: " << username << "\npassword: " << chosen
         << "\nYou must choose a new password after the first login. Delete this file afterwards.\n";
    return "Owner account '" + username + "' created. Its first password is in " + stateFile("owner_password.txt") +
           " (and below). Change it after the first login.\n  owner password: " + chosen;
}

// ---------------- who is asking ----------------

const Account* Api::me() const { return currentUser_.empty() ? nullptr : accounts_.find(currentUser_); }

Session* Api::mySession() { return sessions_.find(currentToken_, nowSeconds()); }

bool Api::staffMode() {
    const Account* account = me();
    Session* session = mySession();
    return account != nullptr && session != nullptr && isStaff(*account) && session->staffMode;
}

bool Api::can(const std::string& permission) {
    return staffMode() && hasPermission(*me(), site_, permission);
}

std::string Api::sessionCookie(const std::string& token, long long maxAge) const {
    // HttpOnly: page scripts cannot read it. SameSite=Lax: other websites cannot send it with their forms.
    std::string cookie = SESSION_COOKIE + "=" + token + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" + std::to_string(maxAge);
    if (secureRequest_) cookie += "; Secure";
    return cookie;
}

void Api::writeMe(JsonWriter& j) {
    const Account* account = me();
    j.beginObject();
    j.key("loggedIn").value(account != nullptr);
    if (account != nullptr) {
        j.key("user").beginObject();
        j.key("username").value(account->username);
        j.key("displayName").value(account->displayName);
        j.key("role").value(roleName(account->role));
        j.key("isStaff").value(isStaff(*account));
        j.key("staffMode").value(staffMode());
        j.key("mustChangePassword").value(account->mustChangePassword);
        j.key("created").value(account->created);
        j.key("permissions").stringArray(permissionsOf(*account, site_));
        j.endObject();
    }
    j.key("site").beginObject();
    j.key("announcement").value(site_.announcement);
    j.key("signupsOpen").value(site_.signupsOpen);
    j.endObject();
    j.endObject();
}

// ---------------- auth endpoints ----------------

HttpResponse Api::authMe() {
    JsonWriter j;
    writeMe(j);
    return jsonResponse(j);
}

HttpResponse Api::loggedIn(const std::string& username, bool remember, int status, const std::string& message) {
    long long lifetime = remember ? SESSION_SECONDS_LONG : SESSION_SECONDS_SHORT;
    currentToken_ = sessions_.create(username, nowSeconds(), lifetime);
    currentUser_ = username;
    saveSessions();
    JsonWriter j;
    j.beginObject().key("message").value(message).key("me");
    writeMe(j);
    j.endObject();
    HttpResponse response = jsonResponse(j, status);
    response.headers["Set-Cookie"] = sessionCookie(currentToken_, lifetime);
    return response;
}

HttpResponse Api::authSignup(const HttpRequest& r) {
    if (!site_.signupsOpen) return errorResponse("New sign-ups are closed at the moment.", 403);
    std::string username = normalizeUsername(r.param("username"));
    std::string password = r.param("password");
    if (password != r.param("password2")) return errorResponse("The two passwords are not the same.");
    std::string displayName = trim(r.param("displayName"));
    if (displayName.empty()) displayName = username;
    std::string problem = accounts_.create(username, displayName, password, Role::User, app_.today());
    if (!problem.empty()) return errorResponse(problem, problem.find("taken") != std::string::npos ? 409 : 400);
    accounts_.find(username)->lastLogin = app_.today();
    saveAccounts();
    audit_.add(username, "signup", "new account");
    return loggedIn(username, r.param("remember") == "1", 201, "Welcome to PantryPal, " + displayName + "!");
}

HttpResponse Api::authLogin(const HttpRequest& r) {
    std::string username = normalizeUsername(r.param("username"));
    std::string password = r.param("password");
    if (username.empty() || password.empty()) return errorResponse("Please enter your username and password.");
    long long now = nowSeconds();
    long long wait = loginGuard_.lockedFor(username, now);
    if (wait > 0) {
        return errorResponse("Too many wrong passwords. Try again in " + std::to_string((wait + 59) / 60) + " minute(s).", 429);
    }
    Account* account = accounts_.find(username);
    // The same message for "no such user" and "wrong password", so nobody can find out which usernames exist.
    if (account == nullptr || !accounts_.verifyPassword(*account, password)) {
        loginGuard_.recordFailure(username, now);
        return errorResponse("Wrong username or password.", 401);
    }
    if (account->banned) return errorResponse("This account has been blocked. Contact the site owner.", 403);
    loginGuard_.recordSuccess(username);
    account->lastLogin = app_.today();
    saveAccounts();
    return loggedIn(account->username, r.param("remember") == "1", 200, "Welcome back, " + account->displayName + "!");
}

HttpResponse Api::authLogout() {
    sessions_.remove(currentToken_);
    saveSessions();
    HttpResponse response = okResponse("You are logged out.");
    response.headers["Set-Cookie"] = sessionCookie("", 0);
    return response;
}

HttpResponse Api::authPassword(const HttpRequest& r) {
    Account* account = accounts_.find(currentUser_);
    if (!accounts_.verifyPassword(*account, r.param("current"))) return errorResponse("Your current password is wrong.");
    std::string password = r.param("password");
    if (password != r.param("password2")) return errorResponse("The two new passwords are not the same.");
    if (password == r.param("current")) return errorResponse("The new password must be different from the old one.");
    std::string problem = checkPassword(password, account->username);
    if (!problem.empty()) return errorResponse(problem);
    accounts_.setPassword(*account, password);
    account->mustChangePassword = false;
    saveAccounts();
    // Log out every other browser (someone may have known the old password).
    bool staff = staffMode();
    sessions_.removeUser(account->username);
    audit_.add(account->username, "password", "changed own password");
    HttpResponse response = loggedIn(account->username, true, 200, "Password changed.");
    if (staff) {
        mySession()->staffMode = true;
        saveSessions();
    }
    return response;
}

HttpResponse Api::authProfile(const HttpRequest& r) {
    Account* account = accounts_.find(currentUser_);
    std::string name = trim(r.param("displayName"));
    std::string problem = checkDisplayName(name);
    if (!problem.empty()) return errorResponse(problem);
    account->displayName = name;
    saveAccounts();
    return authMe();
}

HttpResponse Api::authMode(const HttpRequest& r) {
    const Account* account = me();
    if (!isStaff(*account)) return errorResponse("Only the owner and moderators have a staff mode.", 403);
    Session* session = mySession();
    if (session == nullptr) return errorResponse("Please log in again.", 401);
    session->staffMode = r.param("staff") == "1";
    saveSessions();
    return authMe();
}

void Api::removeUserData(const std::string& username) {
    sessions_.removeUser(username);
    app_.ratings.removeUser(username);
    app_.saveRatings();
    // If the deleted user's files are the ones currently loaded, switch away first.
    if (app_.userFolder() == "users/" + username) app_.useUserFolder("users/" + currentUser_);
    std::error_code ignored;
    fs::remove_all(app_.stateDirectory() + "/users/" + username, ignored);
    accounts_.remove(username);
    saveAccounts();
    saveSessions();
}

HttpResponse Api::authDelete(const HttpRequest& r) {
    const Account* account = me();
    if (account->role == Role::Owner) return errorResponse("The owner account cannot be deleted.", 403);
    if (!accounts_.verifyPassword(*account, r.param("password"))) return errorResponse("Wrong password.");
    std::string username = account->username;
    removeUserData(username);
    audit_.add(username, "delete-account", "deleted own account");
    currentUser_.clear();
    HttpResponse response = okResponse("Your account was deleted.");
    response.headers["Set-Cookie"] = sessionCookie("", 0);
    return response;
}

// ---------------- reading another user's files ----------------

namespace {
struct UserFiles {
    Pantry pantry;
    Favorites favorites;
    ShoppingList shopping;
    CookingHistory history;
};
UserFiles readUserFiles(const std::string& stateDir, const std::string& username) {
    UserFiles f;
    std::string dir = stateDir + "/users/" + username + "/";
    f.pantry.load(dir + "pantry.txt");
    f.favorites.load(dir + "favorites.txt");
    f.shopping.load(dir + "shopping.txt");
    f.history.load(dir + "history.txt");
    return f;
}
// True if 'date' is at most 'days' days before 'today'.
bool within(const std::string& date, const std::string& today, int days) {
    if (!isValidDate(date)) return false;
    int ago = daysBetween(date, today);
    return ago >= 0 && ago < days;
}
}  // namespace

// ---------------- admin endpoints ----------------

HttpResponse Api::adminRoute(const HttpRequest& r) {
    if (!isStaff(*me())) return errorResponse("This page is only for the owner and moderators.", 403);
    if (!staffMode()) return errorResponse("Switch to staff mode first (button at the top of the page).", 403);
    const std::string& p = r.path;
    bool get = r.method == "GET";
    bool post = r.method == "POST";
    if (get && p == "/api/admin/overview") return adminOverview();
    if (get && p == "/api/admin/users") return adminUsers();
    if (get && p == "/api/admin/user") return adminUserDetail(r);
    if (get && p == "/api/admin/users.csv") return adminUsersCsv();
    if (post && p == "/api/admin/role") return adminRole(r);
    if (post && p == "/api/admin/ban") return adminBan(r);
    if (post && p == "/api/admin/resetPassword") return adminResetPassword(r);
    if (post && p == "/api/admin/deleteUser") return adminDeleteUser(r);
    if (get && p == "/api/admin/recipes") return adminRecipes();
    if (post && p == "/api/admin/upload") return adminUpload(r);
    if (post && p == "/api/admin/media/remove") return adminRemoveMedia(r);
    if (p == "/api/admin/site" && (get || post)) return adminSite(r);
    if (get && p == "/api/admin/audit") return adminAudit();
    return errorResponse("Unknown API endpoint: " + r.method + " " + p, 404);
}

HttpResponse Api::adminOverview() {
    std::string today = app_.today();
    int banned = 0, newThisWeek = 0, activeThisWeek = 0, totalCooked = 0;
    std::map<std::string, int> cookedPerRecipe;
    for (const Account& a : accounts_.all()) {
        if (a.banned) banned++;
        if (within(a.created, today, 7)) newThisWeek++;
        if (within(a.lastLogin, today, 7)) activeThisWeek++;
        UserFiles files = readUserFiles(app_.stateDirectory(), a.username);
        for (const CookedEntry& e : files.history.entries()) {
            totalCooked++;
            cookedPerRecipe[e.recipeId]++;
        }
    }
    int community = 0, edited = 0, ratings = 0;
    std::vector<std::pair<int, const Recipe*>> rated; // (average in tenths, recipe)
    for (const Recipe& r : app_.recipes.all()) {
        if (r.userCreated) community++;
        if (app_.isEdited(r.id)) edited++;
        int count = app_.ratings.count(r.id);
        ratings += count;
        if (count > 0) rated.push_back({static_cast<int>(app_.ratings.average(r.id) * 10 + 0.5), &r});
    }
    std::sort(rated.begin(), rated.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<std::pair<int, std::string>> cooked;
    for (const auto& pair : cookedPerRecipe) cooked.push_back({pair.second, pair.first});
    std::sort(cooked.begin(), cooked.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    JsonWriter j;
    j.beginObject();
    j.key("users").value(static_cast<int>(accounts_.all().size()));
    j.key("moderators").value(accounts_.countWithRole(Role::Moderator));
    j.key("banned").value(banned);
    j.key("newThisWeek").value(newThisWeek);
    j.key("activeThisWeek").value(activeThisWeek);
    j.key("sessions").value(static_cast<int>(sessions_.size()));
    j.key("recipes").value(static_cast<int>(app_.recipes.all().size()));
    j.key("communityRecipes").value(community);
    j.key("editedRecipes").value(edited);
    j.key("ratings").value(ratings);
    j.key("totalCooked").value(totalCooked);
    j.key("topRated").beginArray();
    for (size_t i = 0; i < rated.size() && i < 5; i++) {
        j.beginObject().key("id").value(rated[i].second->id).key("name").value(rated[i].second->name);
        j.key("ratingTenths").value(rated[i].first).key("ratingCount").value(app_.ratings.count(rated[i].second->id)).endObject();
    }
    j.endArray();
    j.key("mostCooked").beginArray();
    for (size_t i = 0; i < cooked.size() && i < 5; i++) {
        const Recipe* recipe = app_.recipes.find(cooked[i].second);
        j.beginObject().key("id").value(cooked[i].second).key("name").value(recipe ? recipe->name : cooked[i].second);
        j.key("count").value(cooked[i].first).endObject();
    }
    j.endArray();
    j.key("permissions").stringArray(permissionsOf(*me(), site_));
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminUsers() {
    if (!can(Perm::ViewUsers)) return errorResponse("You may not see the user list.", 403);
    std::map<std::string, int> recipesBy;
    for (const Recipe& r : app_.recipes.all()) {
        if (!r.author.empty()) recipesBy[r.author]++;
    }
    JsonWriter j;
    j.beginObject().key("users").beginArray();
    for (const Account& a : accounts_.all()) {
        UserFiles files = readUserFiles(app_.stateDirectory(), a.username);
        j.beginObject();
        j.key("username").value(a.username);
        j.key("displayName").value(a.displayName);
        j.key("role").value(roleName(a.role));
        j.key("created").value(a.created);
        j.key("lastLogin").value(a.lastLogin);
        j.key("banned").value(a.banned);
        j.key("pantry").value(static_cast<int>(files.pantry.size()));
        j.key("favorites").value(static_cast<int>(files.favorites.ids().size()));
        j.key("cooked").value(static_cast<int>(files.history.entries().size()));
        j.key("recipes").value(recipesBy[a.username]);
        j.endObject();
    }
    j.endArray();
    j.key("canBan").value(can(Perm::BanUsers));
    j.key("isOwner").value(me()->role == Role::Owner);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminUserDetail(const HttpRequest& r) {
    if (!can(Perm::ViewUsers)) return errorResponse("You may not see the user list.", 403);
    const Account* a = accounts_.find(r.param("username"));
    if (a == nullptr) return errorResponse("User not found.", 404);
    UserFiles files = readUserFiles(app_.stateDirectory(), a->username);
    JsonWriter j;
    j.beginObject();
    j.key("username").value(a->username);
    j.key("displayName").value(a->displayName);
    j.key("role").value(roleName(a->role));
    j.key("created").value(a->created);
    j.key("lastLogin").value(a->lastLogin);
    j.key("banned").value(a->banned);
    j.key("mustChangePassword").value(a->mustChangePassword);
    j.key("pantry").beginArray();
    for (const PantryItem& item : files.pantry.items()) {
        j.beginObject().key("name").value(item.name).key("expiry").value(item.expiry).endObject();
    }
    j.endArray();
    j.key("favorites").beginArray();
    for (const std::string& id : files.favorites.ids()) {
        const Recipe* recipe = app_.recipes.find(id);
        if (recipe) j.beginObject().key("id").value(id).key("name").value(recipe->name).endObject();
    }
    j.endArray();
    j.key("shopping").value(static_cast<int>(files.shopping.items().size()));
    j.key("history").beginArray();
    const std::vector<CookedEntry>& entries = files.history.entries();
    for (size_t i = entries.size(), shown = 0; i-- > 0 && shown < 20; shown++) {
        const Recipe* recipe = app_.recipes.find(entries[i].recipeId);
        j.beginObject().key("date").value(entries[i].date).key("name").value(recipe ? recipe->name : entries[i].recipeId).endObject();
    }
    j.endArray();
    j.key("cookedTotal").value(static_cast<int>(entries.size()));
    j.key("recipes").beginArray();
    for (const Recipe& recipe : app_.recipes.all()) {
        if (recipe.author == a->username) j.beginObject().key("id").value(recipe.id).key("name").value(recipe.name).endObject();
    }
    j.endArray();
    j.endObject();
    return jsonResponse(j);
}

// Excel-friendly list of all users (owner only).
HttpResponse Api::adminUsersCsv() {
    if (me()->role != Role::Owner) return errorResponse("Only the owner can download the user list.", 403);
    auto csv = [](const std::string& text) {
        std::string out = "\"";
        for (char c : text) out += (c == '"') ? std::string("\"\"") : std::string(1, c);
        // A leading = + - @ would make Excel run it as a formula.
        if (!text.empty() && std::string("=+-@").find(text[0]) != std::string::npos) out.insert(1, "'");
        return out + "\"";
    };
    std::string body = "username,name,role,created,last login,blocked,pantry items,favorites,meals cooked\r\n";
    for (const Account& a : accounts_.all()) {
        UserFiles files = readUserFiles(app_.stateDirectory(), a.username);
        body += csv(a.username) + "," + csv(a.displayName) + "," + roleName(a.role) + "," + a.created + "," + a.lastLogin +
                "," + (a.banned ? "yes" : "no") + "," + std::to_string(files.pantry.size()) + "," +
                std::to_string(files.favorites.ids().size()) + "," + std::to_string(files.history.entries().size()) + "\r\n";
    }
    HttpResponse response;
    response.contentType = "text/csv; charset=utf-8";
    response.body = body;
    response.headers["Content-Disposition"] = "attachment; filename=\"pantrypal-users-" + app_.today() + ".csv\"";
    response.headers["Cache-Control"] = "no-store";
    return response;
}

HttpResponse Api::adminRole(const HttpRequest& r) {
    if (me()->role != Role::Owner) return errorResponse("Only the owner can change roles.", 403);
    Account* target = accounts_.find(r.param("username"));
    if (target == nullptr) return errorResponse("User not found.", 404);
    if (target->role == Role::Owner) return errorResponse("The owner's role cannot be changed.", 403);
    Role role;
    if (!parseRole(r.param("role"), role) || role == Role::Owner) return errorResponse("Role must be user or moderator.");
    target->role = role;
    saveAccounts();
    audit_.add(currentUser_, "role", target->username + " -> " + roleName(role));
    return okResponse(target->displayName + " is now a " + roleName(role) + ".");
}

HttpResponse Api::adminBan(const HttpRequest& r) {
    if (!can(Perm::BanUsers)) return errorResponse("You may not block users.", 403);
    Account* target = accounts_.find(r.param("username"));
    if (target == nullptr) return errorResponse("User not found.", 404);
    if (target->username == currentUser_) return errorResponse("You cannot block yourself.", 403);
    if (target->role == Role::Owner) return errorResponse("The owner cannot be blocked.", 403);
    if (target->role == Role::Moderator && me()->role != Role::Owner)
        return errorResponse("Only the owner can block a moderator.", 403);
    bool block = r.param("banned") == "1";
    target->banned = block;
    if (block) sessions_.removeUser(target->username); // logged out at once
    saveAccounts();
    saveSessions();
    audit_.add(currentUser_, block ? "block" : "unblock", target->username);
    return okResponse(target->displayName + (block ? " is blocked." : " is unblocked."));
}

HttpResponse Api::adminResetPassword(const HttpRequest& r) {
    if (me()->role != Role::Owner) return errorResponse("Only the owner can reset passwords.", 403);
    Account* target = accounts_.find(r.param("username"));
    if (target == nullptr) return errorResponse("User not found.", 404);
    if (target->role == Role::Owner) return errorResponse("Change your own password on the account page.", 403);
    std::string password = temporaryPassword();
    accounts_.setPassword(*target, password);
    target->mustChangePassword = true;
    sessions_.removeUser(target->username);
    saveAccounts();
    saveSessions();
    audit_.add(currentUser_, "reset-password", target->username);
    JsonWriter j;
    j.beginObject().key("ok").value(true).key("password").value(password);
    j.key("message").value("Give this temporary password to " + target->displayName + ". They must change it when they log in.");
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminDeleteUser(const HttpRequest& r) {
    if (me()->role != Role::Owner) return errorResponse("Only the owner can delete accounts.", 403);
    const Account* target = accounts_.find(r.param("username"));
    if (target == nullptr) return errorResponse("User not found.", 404);
    if (target->role == Role::Owner) return errorResponse("The owner account cannot be deleted.", 403);
    std::string username = target->username;
    removeUserData(username);
    audit_.add(currentUser_, "delete-user", username);
    return okResponse("Account " + username + " deleted.");
}

HttpResponse Api::adminRecipes() {
    if (!can(Perm::EditRecipes) && !can(Perm::EditMedia) && !can(Perm::ModerateRecipes))
        return errorResponse("You may not manage recipes.", 403);
    JsonWriter j;
    j.beginObject().key("recipes").beginArray();
    for (const Recipe& r : app_.recipes.all()) {
        int videos = 0;
        for (size_t s = 1; s <= r.steps.size(); s++) {
            if (!stepVideoUrl(r.id, static_cast<int>(s)).empty()) videos++;
        }
        j.beginObject();
        j.key("id").value(r.id);
        j.key("name").value(r.name);
        j.key("icon").value(r.icon);
        j.key("photo").value(photoUrl(r.id));
        j.key("author").value(r.author);
        j.key("userCreated").value(r.userCreated);
        j.key("edited").value(app_.isEdited(r.id));
        j.key("youtube").value(r.videoUrl);
        j.key("steps").value(static_cast<int>(r.steps.size()));
        j.key("stepVideos").value(videos);
        j.key("ratingTenths").value(static_cast<int>(app_.ratings.average(r.id) * 10 + 0.5));
        j.key("ratingCount").value(app_.ratings.count(r.id));
        j.endObject();
    }
    j.endArray();
    j.key("canEdit").value(can(Perm::EditRecipes));
    j.key("canMedia").value(can(Perm::EditMedia));
    j.key("canDelete").value(can(Perm::ModerateRecipes));
    j.endObject();
    return jsonResponse(j);
}

// ---------------- photos and step videos ----------------

// Checks the first bytes of a file, so a renamed .exe cannot be uploaded as a "photo".
static std::string detectMediaType(const std::string& body) {
    if (body.size() > 3 && static_cast<unsigned char>(body[0]) == 0xFF && static_cast<unsigned char>(body[1]) == 0xD8 &&
        static_cast<unsigned char>(body[2]) == 0xFF)
        return "jpg";
    if (body.size() > 8 && body.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) return "png";
    if (body.size() > 12 && body.compare(4, 4, "ftyp") == 0) return "mp4";
    return "";
}

static const size_t MAX_PHOTO_BYTES = 8 * 1024 * 1024;

// Works out which file a photo / step video request is about: "dishes/<id>.jpg" or "videos/<id>/step-N.mp4".
static std::string mediaPath(const Recipe& recipe, const std::string& kind, const std::string& stepText,
                             const std::string& extension, std::string& problem) {
    if (kind == "photo") return "dishes/" + recipe.id + "." + extension;
    if (kind == "video") {
        int step = 0;
        if (!parseInt(stepText, step) || step < 1 || step > static_cast<int>(recipe.steps.size())) {
            problem = "Step number must be between 1 and " + std::to_string(recipe.steps.size()) + ".";
            return "";
        }
        return "videos/" + recipe.id + "/step-" + std::to_string(step) + ".mp4";
    }
    problem = "Unknown media kind (use photo or video).";
    return "";
}

HttpResponse Api::adminUpload(const HttpRequest& r) {
    if (!can(Perm::EditMedia)) return errorResponse("You may not upload photos or videos.", 403);
    const Recipe* recipe = app_.recipes.find(r.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    std::string kind = r.param("kind");
    std::string type = detectMediaType(r.body);
    if (kind == "photo" && type != "jpg" && type != "png") return errorResponse("Photos must be JPEG or PNG files.");
    if (kind == "video" && type != "mp4") return errorResponse("Step videos must be MP4 files.");
    if (kind == "photo" && r.body.size() > MAX_PHOTO_BYTES) return errorResponse("Photos can be at most 8 MB.", 413);

    std::string problem;
    std::string relative = mediaPath(*recipe, kind, r.param("step"), type, problem);
    if (relative.empty()) return errorResponse(problem);
    std::string full = app_.stateDirectory() + "/uploads/" + relative;
    std::error_code ec;
    fs::create_directories(fs::path(full).parent_path(), ec);
    if (kind == "photo") { // only one photo per recipe: remove the other format
        fs::remove(app_.stateDirectory() + "/uploads/dishes/" + recipe->id + (type == "jpg" ? ".png" : ".jpg"), ec);
    }
    std::ofstream file(full, std::ios::binary);
    if (!file.is_open()) return errorResponse("Could not save the file on the server.", 500);
    file.write(r.body.data(), static_cast<std::streamsize>(r.body.size()));
    file.close();
    hiddenMedia_.erase(relative);
    saveHiddenMedia();
    audit_.add(currentUser_, "upload-" + kind, relative + " (" + std::to_string(r.body.size() / 1024) + " KB)");

    JsonWriter j;
    j.beginObject().key("ok").value(true).key("url").value(mediaUrl(relative)).key("message").value("Uploaded.").endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminRemoveMedia(const HttpRequest& r) {
    if (!can(Perm::EditMedia)) return errorResponse("You may not remove photos or videos.", 403);
    const Recipe* recipe = app_.recipes.find(r.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    std::string kind = r.param("kind");
    std::vector<std::string> candidates;
    std::string problem;
    if (kind == "photo") {
        candidates = {"dishes/" + recipe->id + ".jpg", "dishes/" + recipe->id + ".png"};
    } else {
        std::string relative = mediaPath(*recipe, kind, r.param("step"), "mp4", problem);
        if (relative.empty()) return errorResponse(problem);
        candidates = {relative};
    }
    bool removedUpload = false, hidShipped = false;
    std::error_code ec;
    for (const std::string& relative : candidates) {
        if (isUploaded(relative)) {
            // Removing an upload brings back the shipped file (if there is one).
            fs::remove(app_.stateDirectory() + "/uploads/" + relative, ec);
            removedUpload = true;
        } else if (mediaExists("media/" + relative) && !hiddenMedia_.count(relative)) {
            hiddenMedia_.insert(relative);
            hidShipped = true;
        }
    }
    if (!removedUpload && !hidShipped) return errorResponse("There is nothing to remove.");
    saveHiddenMedia();
    audit_.add(currentUser_, "remove-" + kind, recipe->id + (kind == "video" ? " step " + r.param("step") : ""));
    return okResponse(removedUpload ? "Upload removed." : "Removed.");
}

// ---------------- site settings and activity log ----------------

HttpResponse Api::adminSite(const HttpRequest& r) {
    bool owner = me()->role == Role::Owner;
    if (r.method == "POST") {
        if (r.form.count("announcement")) {
            if (!can(Perm::Announce)) return errorResponse("You may not change the announcement.", 403);
            std::string text = trim(r.param("announcement"));
            for (char& c : text) {
                if (c == '\n' || c == '\r') c = ' ';
            }
            if (text.size() > 240) return errorResponse("The announcement can have at most 240 characters.");
            site_.announcement = text;
            audit_.add(currentUser_, "announcement", text.empty() ? "(removed)" : text);
        }
        if (r.form.count("signupsOpen") || r.form.count("moderatorPermissions")) {
            if (!owner) return errorResponse("Only the owner can change these settings.", 403);
        }
        if (r.form.count("signupsOpen")) {
            site_.signupsOpen = r.param("signupsOpen") == "1";
            audit_.add(currentUser_, "signups", site_.signupsOpen ? "open" : "closed");
        }
        if (r.form.count("moderatorPermissions")) {
            std::vector<std::string> chosen;
            for (const std::string& p : split(r.param("moderatorPermissions"), ',')) {
                const std::vector<std::string>& all = allPermissions();
                if (std::find(all.begin(), all.end(), p) == all.end()) return errorResponse("Unknown permission: " + p);
                chosen.push_back(p);
            }
            site_.moderatorPermissions = chosen;
            audit_.add(currentUser_, "moderator-permissions", chosen.empty() ? "(none)" : join(chosen, ", "));
        }
        saveSite();
    }
    JsonWriter j;
    j.beginObject();
    j.key("announcement").value(site_.announcement);
    j.key("signupsOpen").value(site_.signupsOpen);
    j.key("moderatorPermissions").stringArray(site_.moderatorPermissions);
    j.key("allPermissions").beginArray();
    for (const std::string& p : allPermissions()) j.beginObject().key("id").value(p).key("label").value(permissionLabel(p)).endObject();
    j.endArray();
    j.key("canAnnounce").value(can(Perm::Announce));
    j.key("isOwner").value(owner);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminAudit() {
    if (me()->role != Role::Owner) return errorResponse("Only the owner can see the activity log.", 403);
    JsonWriter j;
    j.beginObject().key("entries").beginArray();
    const std::vector<AuditEntry>& entries = audit_.entries();
    for (size_t i = entries.size(), shown = 0; i-- > 0 && shown < 300; shown++) { // newest first
        j.beginObject().key("when").value(entries[i].when).key("who").value(entries[i].who);
        j.key("action").value(entries[i].action).key("detail").value(entries[i].detail).endObject();
    }
    j.endArray().endObject();
    return jsonResponse(j);
}
