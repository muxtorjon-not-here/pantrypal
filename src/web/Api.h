// Api.h
// Connects web requests (/api/...) to the PantryPal core and answers with JSON.
// All logic stays in the core; these files only read parameters, check them and format answers.
//   Api.cpp       pantry, recipes, shopping, history, settings (the normal user features)
//   AdminApi.cpp  sign up / log in, roles, the admin pages (users, recipe editing, photos, videos)
#ifndef PANTRYPAL_API_H
#define PANTRYPAL_API_H

#include "../core/Accounts.h"
#include "../core/PantryPal.h"
#include "Http.h"
#include "Json.h"

#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <vector>

// Small response helpers shared by Api.cpp and AdminApi.cpp.
HttpResponse jsonResponse(const JsonWriter& j, int status = 200);
HttpResponse errorResponse(const std::string& message, int status = 400);
HttpResponse okResponse(const std::string& message);

const std::string SESSION_COOKIE = "pp_session";

class Api {
public:
    Api(PantryPalApp& app, const std::string& webRoot);

    // Entry point for every HTTP request (API calls and website files).
    HttpResponse handle(const HttpRequest& request);

    // Loads accounts, sessions, site settings and the activity log from the state folder.
    void loadAccounts(std::vector<std::string>& messages);
    // Makes sure the site has an owner. With an empty password a random one is made and the owner must
    // change it after the first login. Returns a message for the server console ("" = owner already exists).
    // With 'resetPassword' an existing owner gets 'password' as the new password (forgotten password).
    std::string ensureOwner(const std::string& username, const std::string& password, bool resetPassword = false);

    // Called after every request that changed data (used for the cloud backup, see DataSync).
    void setChangeListener(std::function<void()> listener) { onChange_ = std::move(listener); }
    // Runs 'work' while no request is changing files (the backup copies files this way).
    void runLocked(const std::function<void()>& work);
    void setHashRoundsForTesting(int rounds) { accounts_.setHashRoundsForTesting(rounds); }

private:
    PantryPalApp& app_;
    std::string webRoot_;
    std::mutex mutex_; // the server is multi-threaded; only one request may change data at a time
    std::function<void()> onChange_;

    AccountStore accounts_;
    SessionStore sessions_;
    LoginGuard loginGuard_;
    SiteSettings site_;
    AuditLog audit_;
    std::set<std::string> hiddenMedia_; // shipped photos/videos the owner removed ("dishes/x.jpg")

    // Who is making the current request. Set in handle() while the mutex is held.
    std::string currentUser_;   // "" = not logged in
    std::string currentToken_;
    bool secureRequest_ = false; // reached us over https (cookies then get the Secure flag)

    HttpResponse dispatch(const HttpRequest& request);
    HttpResponse route(const HttpRequest& request);
    HttpResponse adminRoute(const HttpRequest& request);

    // ---- who is asking ----
    const Account* me() const;
    Session* mySession();
    bool staffMode();                       // staff account with "owner/moderator mode" switched on
    bool can(const std::string& permission); // staff mode + permission
    std::string stateFile(const std::string& name) const;
    void saveAccounts();
    void saveSessions();
    void saveSite();
    std::string sessionCookie(const std::string& token, long long maxAge) const;

    // ---- auth endpoints (AdminApi.cpp) ----
    HttpResponse authMe();
    HttpResponse authSignup(const HttpRequest& request);
    HttpResponse authLogin(const HttpRequest& request);
    HttpResponse authLogout();
    HttpResponse authPassword(const HttpRequest& request);
    HttpResponse authProfile(const HttpRequest& request);
    HttpResponse authMode(const HttpRequest& request);
    HttpResponse authDelete(const HttpRequest& request);
    HttpResponse loggedIn(const std::string& username, bool remember, int status, const std::string& message);

    // ---- admin endpoints (AdminApi.cpp) ----
    HttpResponse adminOverview();
    HttpResponse adminUsers();
    HttpResponse adminUserDetail(const HttpRequest& request);
    HttpResponse adminUsersCsv();
    HttpResponse adminRole(const HttpRequest& request);
    HttpResponse adminBan(const HttpRequest& request);
    HttpResponse adminResetPassword(const HttpRequest& request);
    HttpResponse adminDeleteUser(const HttpRequest& request);
    HttpResponse adminRecipes();
    HttpResponse adminUpload(const HttpRequest& request);
    HttpResponse adminRemoveMedia(const HttpRequest& request);
    HttpResponse adminSite(const HttpRequest& request);
    HttpResponse adminAudit();
    void removeUserData(const std::string& username);

    // ---- user endpoints (Api.cpp) ----
    HttpResponse bootstrap();
    HttpResponse summary();
    HttpResponse pantryList();
    HttpResponse pantryAdd(const HttpRequest& request);
    HttpResponse pantryRemove(const HttpRequest& request);
    HttpResponse pantryExpiry(const HttpRequest& request);
    HttpResponse pantryClear();
    HttpResponse resolve(const HttpRequest& request);
    HttpResponse recipeList(const HttpRequest& request);
    HttpResponse recipeDetail(const HttpRequest& request);
    HttpResponse recipeCreate(const HttpRequest& request);
    HttpResponse recipeUpdate(const HttpRequest& request);
    HttpResponse recipeDelete(const HttpRequest& request);
    HttpResponse recipeRate(const HttpRequest& request);
    HttpResponse randomRecipe();
    HttpResponse favoriteToggle(const HttpRequest& request);
    HttpResponse favoriteList();
    HttpResponse shoppingList();
    HttpResponse shoppingAction(const HttpRequest& request, const std::string& action);
    HttpResponse cooked(const HttpRequest& request);
    HttpResponse historyList();
    HttpResponse settingsUpdate(const HttpRequest& request);

    // Reads the recipe form fields (name, minutes, ingredients, steps...) into 'recipe'.
    void readRecipeForm(const HttpRequest& request, Recipe& recipe, std::vector<std::string>& problems);
    bool canEditRecipe(const Recipe& recipe);
    bool canDeleteRecipe(const Recipe& recipe);

    // ---- media: uploads (state folder) win over the shipped files in web/media ----
    std::string mediaUrl(const std::string& relative) const; // "dishes/x.jpg" -> "/media/dishes/x.jpg?v=.." or ""
    std::string photoUrl(const std::string& recipeId) const; // "" if there is no photo
    std::string stepVideoUrl(const std::string& recipeId, int stepNumber) const; // "" if no clip
    bool isUploaded(const std::string& relative) const;
    bool mediaExists(const std::string& relativePath) const;
    void saveHiddenMedia() const;

    // ---- JSON helpers ----
    std::string displayNameOf(const std::string& username) const;
    void writeRecipeSummary(JsonWriter& j, const MatchResult& match);
    void writePantry(JsonWriter& j);
    void writeSettings(JsonWriter& j);
    void writeShopping(JsonWriter& j);
    void writeStats(JsonWriter& j);
    void writeMe(JsonWriter& j);
};

#endif
