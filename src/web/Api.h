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
#include "Outbound.h"

#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

// Small response helpers shared by Api.cpp and AdminApi.cpp.
HttpResponse jsonResponse(const JsonWriter& j, int status = 200);
HttpResponse errorResponse(const std::string& message, int status = 400);
HttpResponse okResponse(const std::string& message);

// Looks at the first bytes of an uploaded file: "jpg", "png", "mp4", "mov", "webm", "mkv", "wmv" or "" (unknown).
std::string detectMediaType(const std::string& body);

// File endings a step video may have, in the order stepVideoUrl looks for them (mp4 plays everywhere).
const std::vector<std::string> STEP_VIDEO_EXTENSIONS = {"mp4", "webm", "mov", "mkv", "wmv"};

// Line in hidden_media.txt meaning "this step shows no drawn animation" ("animations/plov/step-3").
inline std::string stepAnimationMarker(const std::string& recipeId, int stepNumber) {
    return "animations/" + recipeId + "/step-" + std::to_string(stepNumber);
}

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

    // ---- outside services (all optional; the site works without them) ----
    // Brevo email API key + verified sender address. Without them emails go to <state>/outbox.txt.
    void setEmail(const std::string& apiKey, const std::string& fromEmail, const std::string& fromName);
    // OAuth client id from Google Cloud Console ("....apps.googleusercontent.com"). "" = no Google button.
    void setGoogleClientId(const std::string& clientId) { googleClientId_ = clientId; }
    // Public address used in email links, e.g. https://pantrypal-9650.onrender.com ("" = taken from the request).
    void setSiteUrl(const std::string& url) { siteUrl_ = url; }
    // A function that describes the cloud backup, shown to the owner on the admin page.
    void setBackupStatus(std::function<std::string()> status) { backupStatus_ = std::move(status); }
    // Tests replace the call to Google with a fake one.
    using GoogleVerifier = std::function<std::string(const std::string& token, GoogleIdentity& who)>;
    void setGoogleVerifierForTesting(GoogleVerifier verifier) { googleVerifier_ = std::move(verifier); }
    // The text of the emails written to outbox.txt while no email service is set up (used by tests).
    std::string outboxFile() const { return stateFile("outbox.txt"); }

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
    // Which media files exist, read once at start-up instead of opening files for every recipe card.
    std::set<std::string> shippedMedia_;                // inside web/media ("dishes/plov.jpg")
    std::map<std::string, long long> uploadedMedia_;    // inside <state>/uploads -> version for "?v="
    void indexMedia();
    void rememberUpload(const std::string& relative);

    Mailer mailer_;
    std::string googleClientId_;
    std::string siteUrl_;
    std::string secret_; // random key for the links in emails (kept in <state>/secret.txt)
    std::function<std::string()> backupStatus_;
    GoogleVerifier googleVerifier_;
    GoogleIdentity googleWho_;   // result of the Google check for the current request
    std::string googleError_;
    std::map<std::string, long long> lastEmailSent_; // username -> time, so nobody can flood an inbox
    std::string requestSiteUrl_; // "https://host" of the current request

    // Who is making the current request. Set in handle() while the mutex is held.
    std::string currentUser_;   // "" = not logged in
    std::string currentToken_;
    std::string clientIp_;      // network address of the person asking (for the login lock)
    std::string lang_ = "en";   // language of the texts we send: en, ru or uz (X-Lang header)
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
    HttpResponse authGoogle();
    // Our own "Continue with Google" button: /start sends the browser to Google, Google sends it back to
    // /callback with a signed ticket. The 'state' value (signed with secret_, valid 10 minutes) proves
    // that the sign-in was started on our site.
    HttpResponse authGoogleStart();
    HttpResponse authGoogleCallback(const HttpRequest& request);
    std::string googleRedirectUri() const;
    HttpResponse authEmail(const HttpRequest& request);       // set / change the email address
    HttpResponse authResendVerification();
    HttpResponse authVerify(const HttpRequest& request);      // the link in the verification email
    HttpResponse authNewsletter(const HttpRequest& request);
    HttpResponse authUnsubscribe(const HttpRequest& request); // the link at the bottom of every newsletter
    HttpResponse authForgot(const HttpRequest& request);      // "forgot password": email a reset link
    HttpResponse authReset(const HttpRequest& request);       // set a new password with that link
    // Links in emails carry an HMAC of their content, so nobody can make one up without secret_.
    std::string linkToken(const std::string& purpose, const std::string& data) const;
    std::string siteUrl() const;
    std::string sendVerificationEmail(Account& account); // "" or why it was not sent
    std::string unsubscribeLink(const Account& account) const;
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
    HttpResponse adminRestoreRecipe(const HttpRequest& request);
    HttpResponse adminHideRecipe(const HttpRequest& request);
    HttpResponse adminIngredients();
    HttpResponse adminSaveIngredient(const HttpRequest& request);
    HttpResponse adminIngredientAction(const HttpRequest& request); // delete / reset
    HttpResponse adminGroup(const HttpRequest& request);            // group emoji / rename
    // Staff who work on recipes (edit, media or moderate) also see hidden recipes.
    bool canSeeHidden();
    // The recipe with this id, or nullptr if it does not exist or is hidden from this viewer.
    const Recipe* visibleRecipe(const std::string& id);
    HttpResponse adminUpload(const HttpRequest& request);
    HttpResponse adminRemoveMedia(const HttpRequest& request);
    HttpResponse adminRestoreMedia(const HttpRequest& request);
    HttpResponse adminSite(const HttpRequest& request);
    HttpResponse adminAudit();
    HttpResponse adminEmail();
    HttpResponse adminEmailSend(const HttpRequest& request);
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

    // ---- community (CommunityApi.cpp) ----
    HttpResponse communityList(const HttpRequest& request);     // community recipes, ranked
    HttpResponse communityComments(const HttpRequest& request); // comments of one recipe
    HttpResponse communityVote(const HttpRequest& request);     // like / dislike / take back
    HttpResponse communityComment(const HttpRequest& request);  // new comment or review
    HttpResponse communityDeleteComment(const HttpRequest& request);
    std::map<std::string, long long> lastComment_;              // username -> time (no comment flooding)
    void writeComment(JsonWriter& j, const Comment& c);

    // Reads the recipe form fields (name, minutes, ingredients, steps...) into 'recipe'.
    void readRecipeForm(const HttpRequest& request, Recipe& recipe, std::vector<std::string>& problems);
    bool canEditRecipe(const Recipe& recipe);
    bool canDeleteRecipe(const Recipe& recipe);

    // ---- media: uploads (state folder) win over the shipped files in web/media ----
    std::string mediaUrl(const std::string& relative) const; // "dishes/x.jpg" -> "/media/dishes/x.jpg?v=.." or ""
    std::string photoUrl(const std::string& recipeId) const; // "" if there is no photo
    std::string stepVideoUrl(const std::string& recipeId, int stepNumber) const; // "" if no clip
    bool isUploaded(const std::string& relative) const;
    bool stepVideoUploaded(const std::string& recipeId, int stepNumber) const; // any of STEP_VIDEO_EXTENSIONS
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
    // Ingredient name in the visitor's language (the English name stays the key for every action).
    std::string label(const std::string& ingredientName) const { return app_.translations.ingredient(lang_, ingredientName); }
};

#endif
