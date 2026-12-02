// AdminApi.cpp - sign up, log in, user/owner mode and every admin endpoint (/api/admin/...).
// Every permission check is done here in C++: the browser hides buttons, but the server decides.
#include "../core/Security.h"
#include "../core/StringUtils.h"
#include "Api.h"

#include <algorithm>
#include <cctype>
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
    // The key that signs the links in our emails. Made once and kept, so links still work after a restart.
    std::ifstream secretFile(stateFile("secret.txt"));
    std::getline(secretFile, secret_);
    secret_ = trim(secret_);
    if (secret_.size() < 32) {
        secret_ = randomHex(32);
        std::ofstream(stateFile("secret.txt")) << secret_ << "\n";
    }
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
        j.key("email").value(account->email);
        j.key("emailVerified").value(account->emailVerified);
        j.key("newsletter").value(account->newsletter);
        j.key("hasPassword").value(account->hasPassword());
        j.key("google").value(!account->googleId.empty());
        j.endObject();
    }
    j.key("site").beginObject();
    j.key("announcement").value(site_.announcement);
    j.key("signupsOpen").value(site_.signupsOpen);
    j.key("googleClientId").value(googleClientId_);
    j.key("emailEnabled").value(mailer_.configured());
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
    // Sign-up only needs a username and a password. The email is optional here: users add it later on
    // the account page. If one is sent anyway, it is checked the same way as there.
    std::string email = normalizeEmail(r.param("email"));
    if (!email.empty()) {
        std::string emailProblem = checkEmail(email);
        if (!emailProblem.empty()) return errorResponse(emailProblem);
        if (accounts_.findByEmail(email) != nullptr) return errorResponse("An account with this email already exists. Log in instead.", 409);
    }
    std::string problem = accounts_.create(username, displayName, password, Role::User, app_.today());
    if (!problem.empty()) return errorResponse(problem, problem.find("taken") != std::string::npos ? 409 : 400);
    Account* account = accounts_.find(username);
    account->lastLogin = app_.today();
    account->email = email;
    account->newsletter = r.param("newsletter", "1") == "1";
    saveAccounts();
    audit_.add(username, "signup", "new account");
    // The site can be used right away; the account page reminds the user to click the link.
    if (!email.empty()) sendVerificationEmail(*account);
    return loggedIn(username, r.param("remember") == "1", 201, "Welcome to PantryPal, " + displayName + "!");
}

HttpResponse Api::authLogin(const HttpRequest& r) {
    std::string username = normalizeUsername(r.param("username"));
    std::string password = r.param("password");
    if (username.empty() || password.empty()) return errorResponse("Please enter your username and password.");
    // People often type their email instead of the username: accept both.
    if (username.find('@') != std::string::npos) {
        if (const Account* byEmail = accounts_.findByEmail(username)) username = byEmail->username;
    }
    long long now = nowSeconds();
    std::string lockKey = username + "|" + clientIp_;
    long long wait = loginGuard_.lockedFor(lockKey, now);
    if (wait > 0) {
        return errorResponse("Too many wrong passwords. Try again in " + std::to_string((wait + 59) / 60) + " minute(s).", 429);
    }
    Account* account = accounts_.find(username);
    // The same message for "no such user" and "wrong password", so nobody can find out which usernames exist.
    if (account == nullptr || !accounts_.verifyPassword(*account, password)) {
        loginGuard_.recordFailure(lockKey, now);
        if (account != nullptr && !account->hasPassword())
            return errorResponse("This account uses Google sign-in. Press \"Sign in with Google\".", 401);
        return errorResponse("Wrong username or password.", 401);
    }
    if (account->banned) return errorResponse("This account has been blocked. Contact the site owner.", 403);
    loginGuard_.recordSuccess(lockKey);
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
    // Accounts made with Google have no password yet: they may set one without typing an old one.
    bool firstPassword = !account->hasPassword();
    if (!firstPassword && !accounts_.verifyPassword(*account, r.param("current"))) return errorResponse("Your current password is wrong.");
    std::string password = r.param("password");
    if (password != r.param("password2")) return errorResponse("The two new passwords are not the same.");
    if (!firstPassword && password == r.param("current")) return errorResponse("The new password must be different from the old one.");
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
    app_.community.removeUser(username);
    app_.saveCommunity();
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
    if (account->hasPassword() ? !accounts_.verifyPassword(*account, r.param("password"))
                               : r.param("password") != account->username)
        return errorResponse(account->hasPassword() ? "Wrong password." : "Type your username to confirm.");
    std::string username = account->username;
    removeUserData(username);
    audit_.add(username, "delete-account", "deleted own account");
    currentUser_.clear();
    HttpResponse response = okResponse("Your account was deleted.");
    response.headers["Set-Cookie"] = sessionCookie("", 0);
    return response;
}

// ---------------- email address, verification, newsletter ----------------

std::string Api::linkToken(const std::string& purpose, const std::string& data) const {
    return toHex(hmacSha256(secret_, purpose + "|" + data));
}

std::string Api::siteUrl() const {
    std::string url = siteUrl_.empty() ? requestSiteUrl_ : siteUrl_;
    while (!url.empty() && url.back() == '/') url.pop_back();
    return url;
}

std::string Api::unsubscribeLink(const Account& account) const {
    return siteUrl() + "/api/auth/unsubscribe?u=" + account.username + "&t=" + linkToken("unsubscribe", account.username);
}

// The link is valid for 3 days and only for the address it was sent to (changing the email makes it useless).
const long long VERIFY_LINK_SECONDS = 3LL * 24 * 60 * 60;
// One email per minute per person, so nobody can use our site to flood an inbox.
const long long EMAIL_PAUSE_SECONDS = 60;

std::string Api::sendVerificationEmail(Account& account) {
    if (account.email.empty()) return "Add an email address first.";
    if (account.emailVerified) return "Your email address is already verified.";
    long long now = nowSeconds();
    long long& last = lastEmailSent_[account.username];
    if (now - last < EMAIL_PAUSE_SECONDS) return "Please wait a minute before asking for another email.";
    last = now;
    std::string expires = std::to_string(now + VERIFY_LINK_SECONDS);
    std::string link = siteUrl() + "/api/auth/verify?u=" + account.username + "&x=" + expires + "&t=" +
                       linkToken("verify", account.username + "|" + account.email + "|" + expires);
    Email email;
    email.to = account.email;
    email.subject = "Confirm your PantryPal email address";
    email.text = "Hi " + account.displayName + ",\n\nPlease confirm that this is your email address by opening this link:\n" +
                 link + "\n\nThe link works for 3 days. If you did not create a PantryPal account, just ignore this email.\n\n"
                 "PantryPal - Team Byte Bites";
    mailer_.send(email);
    return "";
}

HttpResponse Api::authEmail(const HttpRequest& r) {
    Account* account = accounts_.find(currentUser_);
    std::string email = normalizeEmail(r.param("email"));
    std::string problem = checkEmail(email);
    if (!problem.empty()) return errorResponse(problem);
    if (email == account->email) return errorResponse("That is already your email address.");
    const Account* other = accounts_.findByEmail(email);
    if (other != nullptr && other->username != account->username) return errorResponse("Another account already uses this email.", 409);
    account->email = email;
    account->emailVerified = false;
    saveAccounts();
    audit_.add(account->username, "email", "changed email address");
    lastEmailSent_.erase(account->username); // a new address always gets its link at once
    std::string notSent = sendVerificationEmail(*account);
    JsonWriter j;
    j.beginObject().key("message").value(notSent.empty() ? "Saved. We sent a confirmation link to " + email + "." : notSent);
    j.key("me");
    writeMe(j);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::authResendVerification() {
    std::string notSent = sendVerificationEmail(*accounts_.find(currentUser_));
    if (!notSent.empty()) return errorResponse(notSent, notSent.find("wait") != std::string::npos ? 429 : 400);
    return okResponse("We sent the link again. Check your inbox (and the spam folder).");
}

// Opened from the email, so it answers with a redirect to a page of the website instead of JSON.
static HttpResponse redirectTo(const std::string& location) {
    HttpResponse response;
    response.status = 302;
    response.headers["Location"] = location;
    response.headers["Cache-Control"] = "no-store";
    return response;
}

HttpResponse Api::authVerify(const HttpRequest& r) {
    Account* account = accounts_.find(r.param("u"));
    long long expires = 0;
    try {
        expires = std::stoll(r.param("x"));
    } catch (...) {
        expires = 0;
    }
    bool valid = account != nullptr && !account->email.empty() && expires > nowSeconds() &&
                 constantTimeEquals(r.param("t"), linkToken("verify", account->username + "|" + account->email + "|" + r.param("x")));
    if (!valid) return redirectTo("/#/notice/verify-failed");
    if (!account->emailVerified) {
        account->emailVerified = true;
        saveAccounts();
        audit_.add(account->username, "email-verified", account->email);
    }
    return redirectTo("/#/notice/verified");
}

HttpResponse Api::authNewsletter(const HttpRequest& r) {
    Account* account = accounts_.find(currentUser_);
    account->newsletter = r.param("on") == "1";
    saveAccounts();
    return authMe();
}

HttpResponse Api::authUnsubscribe(const HttpRequest& r) {
    Account* account = accounts_.find(r.param("u"));
    if (account == nullptr || !constantTimeEquals(r.param("t"), linkToken("unsubscribe", account->username)))
        return redirectTo("/#/notice/unsubscribe-failed");
    account->newsletter = false;
    saveAccounts();
    return redirectTo("/#/notice/unsubscribed");
}

// ---------------- forgotten password ----------------
// The reset link contains an HMAC of the CURRENT password hash, so it stops working once it has been used.
const long long RESET_LINK_SECONDS = 60 * 60; // 1 hour

HttpResponse Api::authForgot(const HttpRequest& r) {
    std::string who = trim(r.param("who"));
    if (who.empty()) return errorResponse("Please enter your email address or username.");
    Account* account = who.find('@') != std::string::npos ? accounts_.findByEmail(who) : accounts_.find(who);
    // Always the same answer, so nobody can find out which emails have an account.
    HttpResponse same = okResponse("If an account with a verified email exists, we sent it a link to choose a new password.");
    if (account == nullptr || !account->emailVerified || account->banned) return same;
    long long now = nowSeconds();
    long long& last = lastEmailSent_["reset:" + account->username];
    if (now - last < EMAIL_PAUSE_SECONDS) return same;
    last = now;
    std::string expires = std::to_string(now + RESET_LINK_SECONDS);
    std::string token = linkToken("reset", account->username + "|" + account->passwordHash + "|" + expires);
    Email email;
    email.to = account->email;
    email.subject = "Choose a new PantryPal password";
    email.text = "Hi " + account->displayName + ",\n\nSomeone (hopefully you) asked to reset the password of your PantryPal account \"" +
                 account->username + "\". Open this link to choose a new one:\n" + siteUrl() + "/#/reset/" + account->username +
                 "." + expires + "." + token + "\n\nThe link works for 1 hour. If you did not ask for this, ignore this email - "
                 "your password stays the same.\n\nPantryPal - Team Byte Bites";
    mailer_.send(email);
    audit_.add(account->username, "forgot-password", "reset link emailed");
    return same;
}

HttpResponse Api::authReset(const HttpRequest& r) {
    Account* account = accounts_.find(r.param("u"));
    long long expires = 0;
    try {
        expires = std::stoll(r.param("x"));
    } catch (...) {
        expires = 0;
    }
    bool valid = account != nullptr && expires > nowSeconds() &&
                 constantTimeEquals(r.param("t"), linkToken("reset", account->username + "|" + account->passwordHash + "|" + r.param("x")));
    if (!valid) return errorResponse("This link has expired or was already used. Ask for a new one.", 400);
    if (account->banned) return errorResponse("This account has been blocked. Contact the site owner.", 403);
    std::string password = r.param("password");
    if (password != r.param("password2")) return errorResponse("The two new passwords are not the same.");
    std::string problem = checkPassword(password, account->username);
    if (!problem.empty()) return errorResponse(problem);
    accounts_.setPassword(*account, password);
    account->mustChangePassword = false;
    account->lastLogin = app_.today();
    saveAccounts();
    sessions_.removeUser(account->username); // log out everywhere: someone may have known the old password
    audit_.add(account->username, "reset-password", "with email link");
    return loggedIn(account->username, true, 200, "Password changed. Welcome back, " + account->displayName + "!");
}

// ---------------- Google sign-in ----------------
// The browser shows Google's button; Google gives it a signed ticket (ID token). handle() already asked Google
// whether the ticket is real (googleWho_ / googleError_); here we find or create the matching account.
HttpResponse Api::authGoogle() {
    if (!googleError_.empty()) return errorResponse(googleError_, 401);
    const GoogleIdentity& who = googleWho_;
    std::string email = normalizeEmail(who.email);
    if (!checkEmail(email).empty()) return errorResponse("Google sent an email address PantryPal cannot use.");
    bool created = false;
    Account* account = accounts_.findByGoogleId(who.googleId);
    if (account == nullptr) {
        account = accounts_.findByEmail(email);
        if (account != nullptr && !account->emailVerified) {
            // Someone typed this address without proving it is theirs. Google just proved it belongs to this
            // person, so the unproven claim is removed instead of handing that account over.
            audit_.add(account->username, "email", "unverified address removed (claimed with Google by its owner)");
            account->email.clear();
            account = nullptr;
        }
        if (account != nullptr) account->googleId = who.googleId; // link Google to the existing account
    }
    if (account == nullptr) {
        if (!site_.signupsOpen) return errorResponse("New sign-ups are closed at the moment.", 403);
        std::string username = accounts_.freeUsernameFor(email);
        std::string name = trim(who.name);
        if (!checkDisplayName(name).empty()) name = username;
        std::string problem = accounts_.createWithGoogle(username, name, email, who.googleId, app_.today());
        if (!problem.empty()) return errorResponse(problem);
        account = accounts_.find(username);
        audit_.add(username, "signup", "new account with Google");
        created = true;
    }
    if (account->banned) return errorResponse("This account has been blocked. Contact the site owner.", 403);
    if (account->email.empty() || account->email == email) {
        account->email = email;
        account->emailVerified = true;
    }
    account->lastLogin = app_.today();
    saveAccounts();
    return loggedIn(account->username, true, created ? 201 : 200,
                    (created ? "Welcome to PantryPal, " : "Welcome back, ") + account->displayName + "!");
}

// ---------------- "Continue with Google" with our own button ----------------

// Percent-encoding for a value inside a URL ("https://a/b" -> "https%3A%2F%2Fa%2Fb").
static std::string urlEncode(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

const long long GOOGLE_STATE_SECONDS = 10 * 60;

std::string Api::googleRedirectUri() const { return siteUrl() + "/api/auth/google/callback"; }

HttpResponse Api::authGoogleStart() {
    if (googleClientId_.empty()) return redirectTo("/#/notice/google-failed");
    // state = "expiry.signature". Google gives it back unchanged and also puts it into the ticket as the
    // nonce, so a ticket made for another site or an old sign-in cannot be replayed here.
    std::string expires = std::to_string(nowSeconds() + GOOGLE_STATE_SECONDS);
    std::string state = expires + "." + linkToken("google", expires);
    std::string url = "https://accounts.google.com/o/oauth2/v2/auth?client_id=" + urlEncode(googleClientId_) +
                      "&redirect_uri=" + urlEncode(googleRedirectUri()) +
                      "&response_type=id_token&response_mode=form_post&scope=openid%20email%20profile" +
                      "&prompt=select_account&state=" + state + "&nonce=" + state;
    return redirectTo(url);
}

HttpResponse Api::authGoogleCallback(const HttpRequest& r) {
    std::string state = r.param("state");
    size_t dot = state.find('.');
    long long expires = 0;
    try {
        expires = dot == std::string::npos ? 0 : std::stoll(state.substr(0, dot));
    } catch (...) {
        expires = 0;
    }
    bool stateOk = expires > nowSeconds() && expires <= nowSeconds() + GOOGLE_STATE_SECONDS &&
                   constantTimeEquals(state.substr(dot + 1), linkToken("google", state.substr(0, dot)));
    if (!stateOk || r.param("id_token").empty()) return redirectTo("/#/notice/google-failed");
    if (googleError_.empty() && googleWho_.nonce != state) googleError_ = "Google sign-in failed.";
    HttpResponse answer = authGoogle();
    if (answer.status >= 400) return redirectTo("/#/notice/google-failed");
    // Logged in: keep the session cookie, but send the browser back to the website instead of JSON.
    HttpResponse back = redirectTo("/#/");
    back.headers["Set-Cookie"] = answer.headers["Set-Cookie"];
    return back;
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
    if (post && p == "/api/admin/recipes/restore") return adminRestoreRecipe(r);
    if (post && p == "/api/admin/recipes/hide") return adminHideRecipe(r);
    if (get && p == "/api/admin/ingredients") return adminIngredients();
    if (post && p == "/api/admin/ingredients/save") return adminSaveIngredient(r);
    if (post && (p == "/api/admin/ingredients/delete" || p == "/api/admin/ingredients/reset")) return adminIngredientAction(r);
    if (post && (p == "/api/admin/groups/icon" || p == "/api/admin/groups/rename")) return adminGroup(r);
    if (post && p == "/api/admin/upload") return adminUpload(r);
    if (post && p == "/api/admin/media/remove") return adminRemoveMedia(r);
    if (post && p == "/api/admin/media/restore") return adminRestoreMedia(r);
    if (p == "/api/admin/site" && (get || post)) return adminSite(r);
    if (get && p == "/api/admin/audit") return adminAudit();
    if (get && p == "/api/admin/email") return adminEmail();
    if (post && p == "/api/admin/email/send") return adminEmailSend(r);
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
    if (me()->role == Role::Owner) {
        // Is the data safe on free hosting? The owner sees the backup state right on the admin page.
        j.key("backup").value(backupStatus_ ? backupStatus_() : "Cloud backup is off: data lives only on this computer.");
        j.key("backupOk").value(backupStatus_ && backupStatus_().rfind("OK", 0) == 0);
        j.key("emailStatus").value(mailer_.status());
    }
    j.endObject();
    return jsonResponse(j);
}

// ---------------- newsletter emails ----------------

// Who gets a newsletter: not blocked, has an address, did not unsubscribe (and verified it, if asked).
static bool newsletterRecipient(const Account& a, bool verifiedOnly) {
    return !a.banned && !a.email.empty() && a.newsletter && (a.emailVerified || !verifiedOnly);
}

HttpResponse Api::adminEmail() {
    if (!can(Perm::SendEmail)) return errorResponse("You may not send emails to users.", 403);
    int verified = 0, all = 0, noEmail = 0, unsubscribed = 0;
    for (const Account& a : accounts_.all()) {
        if (a.email.empty()) noEmail++;
        else if (!a.newsletter) unsubscribed++;
        if (newsletterRecipient(a, true)) verified++;
        if (newsletterRecipient(a, false)) all++;
    }
    JsonWriter j;
    j.beginObject();
    j.key("configured").value(mailer_.configured());
    j.key("status").value(mailer_.status());
    j.key("verified").value(verified);
    j.key("all").value(all);
    j.key("noEmail").value(noEmail);
    j.key("unsubscribed").value(unsubscribed);
    j.key("myEmail").value(me()->email);
    j.endObject();
    return jsonResponse(j);
}

const size_t MAX_EMAIL_SUBJECT = 150;
const size_t MAX_EMAIL_MESSAGE = 5000;

HttpResponse Api::adminEmailSend(const HttpRequest& r) {
    if (!can(Perm::SendEmail)) return errorResponse("You may not send emails to users.", 403);
    std::string subject = trim(r.param("subject"));
    std::string message = trim(r.param("message"));
    for (char& c : subject) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    if (subject.empty()) return errorResponse("Please write a subject.");
    if (subject.size() > MAX_EMAIL_SUBJECT) return errorResponse("The subject can have at most 150 characters.");
    if (message.empty()) return errorResponse("Please write a message.");
    if (message.size() > MAX_EMAIL_MESSAGE) return errorResponse("The message can have at most 5000 characters.");
    std::string audience = r.param("audience", "verified");
    if (audience != "verified" && audience != "all" && audience != "me")
        return errorResponse("Choose who gets the email: verified, all or me.");

    std::vector<const Account*> recipients;
    if (audience == "me") {
        if (me()->email.empty()) return errorResponse("Add your own email address on the account page first.");
        recipients.push_back(me());
    } else {
        for (const Account& a : accounts_.all()) {
            if (newsletterRecipient(a, audience == "verified")) recipients.push_back(&a);
        }
    }
    if (recipients.empty()) return errorResponse("Nobody would get this email yet.");
    for (const Account* a : recipients) {
        Email email;
        email.to = a->email;
        email.subject = subject;
        email.text = "Hi " + a->displayName + ",\n\n" + message + "\n\n--\nPantryPal - " + siteUrl() +
                     "\nYou get this email because you have a PantryPal account. Unsubscribe: " + unsubscribeLink(*a);
        mailer_.send(email);
    }
    if (audience != "me") audit_.add(currentUser_, "newsletter", subject + " (" + std::to_string(recipients.size()) + " recipients)");
    std::string count = std::to_string(recipients.size());
    return okResponse(audience == "me" ? "Test email sent to " + me()->email + "."
                                       : "Sending to " + count + " user(s). It continues in the background.");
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
        j.key("email").value(a.email);
        j.key("emailVerified").value(a.emailVerified);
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
        j.key("hidden").value(r.hidden);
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
    // Deleted built-in recipes, so they can be restored (only for people who may delete).
    j.key("deleted").beginArray();
    if (can(Perm::ModerateRecipes)) {
        for (const std::string& id : app_.deletedRecipeIds()) {
            j.beginObject().key("id").value(id).key("name").value(app_.shippedRecipeName(id)).endObject();
        }
    }
    j.endArray();
    j.endObject();
    return jsonResponse(j);
}

// Hides a recipe from normal users (hidden=1) or shows it again (hidden=0). Same permission as deleting,
// but nothing is lost: ratings, comments, edits and media all stay.
HttpResponse Api::adminHideRecipe(const HttpRequest& r) {
    if (!can(Perm::ModerateRecipes)) return errorResponse("You may not hide recipes.", 403);
    std::string id = r.param("id");
    std::string value = r.param("hidden");
    if (value != "1" && value != "0") return errorResponse("hidden must be 1 or 0.");
    bool hide = value == "1";
    if (!app_.setRecipeHidden(id, hide)) return errorResponse("Recipe not found.", 404);
    audit_.add(currentUser_, hide ? "hide-recipe" : "show-recipe", id);
    return okResponse(hide ? "Recipe hidden. Only staff can see it now." : "Recipe is visible to everyone again.");
}

HttpResponse Api::adminRestoreRecipe(const HttpRequest& r) {
    if (!can(Perm::ModerateRecipes)) return errorResponse("You may not restore recipes.", 403);
    std::string id = r.param("id");
    std::string problem = app_.restoreRecipe(id);
    if (!problem.empty()) return errorResponse(problem, 400);
    audit_.add(currentUser_, "restore-recipe", id);
    return okResponse("Recipe restored.");
}

// ---------------- photos and step videos ----------------

// Checks the first bytes of a file, so a renamed .exe cannot be uploaded as a "photo".
// Every format starts with its own fixed "magic" bytes, so the file name is never trusted.
std::string detectMediaType(const std::string& body) {
    auto byteAt = [&](size_t i) { return static_cast<unsigned char>(body[i]); };
    if (body.size() > 3 && byteAt(0) == 0xFF && byteAt(1) == 0xD8 && byteAt(2) == 0xFF) return "jpg";
    if (body.size() > 8 && body.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) return "png";
    // MP4 and MOV are both "ISO media" files: bytes 4-7 say "ftyp", bytes 8-11 name the brand ("qt  " = QuickTime).
    if (body.size() > 12 && body.compare(4, 4, "ftyp") == 0) return body.compare(8, 4, "qt  ") == 0 ? "mov" : "mp4";
    // Old QuickTime files have no "ftyp" and start straight with a "moov"/"mdat"/"wide"/"free" box.
    if (body.size() > 12) {
        std::string box = body.substr(4, 4);
        if (box == "moov" || box == "mdat" || box == "wide" || box == "free") return "mov";
    }
    // WebM and MKV are both Matroska (EBML header 1A 45 DF A3); the header names the "DocType" a bit later.
    if (body.size() > 4 && byteAt(0) == 0x1A && byteAt(1) == 0x45 && byteAt(2) == 0xDF && byteAt(3) == 0xA3) {
        std::string header = body.substr(0, std::min<size_t>(body.size(), 64));
        return header.find("webm") != std::string::npos ? "webm" : "mkv";
    }
    // WMV is an ASF file, which starts with a fixed 16-byte id (we check the first 8).
    if (body.size() > 16 && body.compare(0, 8, "\x30\x26\xB2\x75\x8E\x66\xCF\x11") == 0) return "wmv";
    return "";
}

static bool isVideoType(const std::string& type) {
    return std::find(STEP_VIDEO_EXTENSIONS.begin(), STEP_VIDEO_EXTENSIONS.end(), type) != STEP_VIDEO_EXTENSIONS.end();
}

static const size_t MAX_PHOTO_BYTES = 8 * 1024 * 1024;

// Works out which file a photo / step video request is about: "dishes/<id>.jpg" or "videos/<id>/step-N.<ext>".
static std::string mediaPath(const Recipe& recipe, const std::string& kind, const std::string& stepText,
                             const std::string& extension, std::string& problem) {
    if (kind == "photo") return "dishes/" + recipe.id + "." + extension;
    if (kind == "video" || kind == "animation") {
        int step = 0;
        if (!parseInt(stepText, step) || step < 1 || step > static_cast<int>(recipe.steps.size())) {
            problem = "Step number must be between 1 and " + std::to_string(recipe.steps.size()) + ".";
            return "";
        }
        // "animation" is not a file: it is a marker in hidden_media.txt that turns the drawn
        // SVG animations of this step off, so the step can have no picture at all.
        if (kind == "animation") return stepAnimationMarker(recipe.id, step);
        return "videos/" + recipe.id + "/step-" + std::to_string(step) + "." + extension;
    }
    problem = "Unknown media kind (use photo, video or animation).";
    return "";
}

HttpResponse Api::adminUpload(const HttpRequest& r) {
    if (!can(Perm::EditMedia)) return errorResponse("You may not upload photos or videos.", 403);
    const Recipe* recipe = app_.recipes.find(r.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    std::string kind = r.param("kind");
    std::string type = detectMediaType(r.body);
    if (kind == "photo" && type != "jpg" && type != "png") return errorResponse("Photos must be JPEG or PNG files.");
    if (kind == "video" && !isVideoType(type))
        return errorResponse("Step videos must be MP4, WebM, MOV, MKV or WMV files.");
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

    std::string note = "Uploaded.";
    if (kind == "video" && (type == "mov" || type == "mkv" || type == "wmv")) {
        // Browsers cannot play WMV, and many MOV/MKV files use codecs they do not know, so we turn them
        // into MP4 with ffmpeg when the server has it. WebM already plays everywhere and is kept as it is.
        std::string mp4Relative = relative.substr(0, relative.size() - type.size()) + "mp4";
        std::string mp4Full = app_.stateDirectory() + "/uploads/" + mp4Relative;
        std::string temporary = mp4Full + ".converting.mp4"; // never seen by the browser while ffmpeg works
        if (convertVideoToMp4(full, temporary)) {
            fs::remove(full, ec);
            fs::rename(temporary, mp4Full, ec);
            if (ec) return errorResponse("Could not save the converted video on the server.", 500);
            rememberUpload(relative); // forgets the original, it is gone
            relative = mp4Relative;
            note = "Uploaded and converted to MP4.";
        } else if (type == "wmv") {
            fs::remove(full, ec);
            return errorResponse("Browsers cannot play WMV and this server has no ffmpeg to convert it. "
                                 "Please convert the video to MP4 or WebM first.");
        } else {
            note = "Uploaded (not converted: the server has no ffmpeg, so some browsers may not play this " + type +
                   " file; MP4 or WebM is safest).";
        }
    }
    if (kind == "video") { // only one clip per step: remove the same step in the other formats
        std::string stem = relative.substr(0, relative.rfind('.') + 1);
        for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
            if (stem + ext == relative) continue;
            fs::remove(app_.stateDirectory() + "/uploads/" + stem + ext, ec);
            rememberUpload(stem + ext);
        }
    }
    rememberUpload(relative);
    if (kind == "photo") rememberUpload("dishes/" + recipe->id + (type == "jpg" ? ".png" : ".jpg"));
    hiddenMedia_.erase(relative);
    saveHiddenMedia();
    audit_.add(currentUser_, "upload-" + kind, relative + " (" + std::to_string(r.body.size() / 1024) + " KB)");

    JsonWriter j;
    j.beginObject().key("ok").value(true).key("url").value(mediaUrl(relative)).key("message").value(note).endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminRemoveMedia(const HttpRequest& r) {
    if (!can(Perm::EditMedia)) return errorResponse("You may not remove photos or videos.", 403);
    const Recipe* recipe = app_.recipes.find(r.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    std::string kind = r.param("kind");
    std::vector<std::string> candidates;
    std::string problem;
    if (kind == "animation") {
        std::string marker = mediaPath(*recipe, kind, r.param("step"), "", problem);
        if (marker.empty()) return errorResponse(problem);
        if (hiddenMedia_.count(marker)) return errorResponse("This step's animation is already turned off.");
        hiddenMedia_.insert(marker);
        saveHiddenMedia();
        audit_.add(currentUser_, "remove-animation", recipe->id + " step " + r.param("step"));
        return okResponse("Animation turned off for this step.");
    }
    if (kind == "photo") {
        candidates = {"dishes/" + recipe->id + ".jpg", "dishes/" + recipe->id + ".png"};
    } else {
        for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
            std::string relative = mediaPath(*recipe, kind, r.param("step"), ext, problem);
            if (relative.empty()) return errorResponse(problem);
            candidates.push_back(relative);
        }
    }
    bool removedUpload = false, hidShipped = false;
    std::error_code ec;
    for (const std::string& relative : candidates) {
        if (isUploaded(relative)) {
            // Removing an upload brings back the shipped file (if there is one).
            fs::remove(app_.stateDirectory() + "/uploads/" + relative, ec);
            rememberUpload(relative); // forgets it, the file is gone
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

// Undoes a removal of a built-in file: shows a hidden shipped photo/clip again, or turns a step's
// drawn animation back on. (Deleted uploads are gone for good; they can only be uploaded again.)
HttpResponse Api::adminRestoreMedia(const HttpRequest& r) {
    if (!can(Perm::EditMedia)) return errorResponse("You may not change photos or videos.", 403);
    const Recipe* recipe = app_.recipes.find(r.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    std::string kind = r.param("kind");
    std::vector<std::string> candidates;
    std::string problem;
    if (kind == "photo") {
        candidates = {"dishes/" + recipe->id + ".jpg", "dishes/" + recipe->id + ".png"};
    } else if (kind == "animation") {
        std::string marker = mediaPath(*recipe, kind, r.param("step"), "", problem);
        if (marker.empty()) return errorResponse(problem);
        candidates.push_back(marker);
    } else {
        for (const std::string& ext : STEP_VIDEO_EXTENSIONS) {
            std::string relative = mediaPath(*recipe, kind, r.param("step"), ext, problem);
            if (relative.empty()) return errorResponse(problem);
            candidates.push_back(relative);
        }
    }
    bool restored = false;
    for (const std::string& relative : candidates) {
        if (hiddenMedia_.erase(relative) > 0) restored = true;
    }
    if (!restored) return errorResponse("There is nothing to bring back.");
    saveHiddenMedia();
    audit_.add(currentUser_, "restore-" + kind, recipe->id + (kind == "photo" ? "" : " step " + r.param("step")));
    return okResponse("Restored.");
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

// ---------------- ingredient catalog ----------------
// ingredients.txt stays as shipped; PantryPalApp keeps the changes in the state folder (see PantryPal.h).

HttpResponse Api::adminIngredients() {
    if (!can(Perm::EditIngredients)) return errorResponse("You may not change ingredients.", 403);
    JsonWriter j;
    j.beginObject().key("ingredients").beginArray();
    for (const Ingredient& ing : app_.catalog.all()) {
        j.beginObject();
        j.key("name").value(ing.name);
        j.key("category").value(ing.category);
        j.key("icon").value(ing.icon);
        j.key("price").value(ing.priceUzs);
        j.key("unit").value(ing.buyUnit);
        j.key("staple").value(ing.staple);
        j.key("aliases").stringArray(ing.aliases);
        j.key("shipped").value(app_.isShippedIngredient(ing.name));
        j.key("edited").value(app_.isIngredientEdited(ing.name));
        j.key("recipes").value(static_cast<int>(app_.recipesUsing(ing.name).size()));
        j.endObject();
    }
    j.endArray();
    j.key("groups").beginArray();
    for (const std::string& group : app_.catalog.categories()) {
        int count = 0;
        for (const Ingredient& ing : app_.catalog.all()) count += ing.category == group ? 1 : 0;
        auto icon = app_.groupIcons().find(group);
        j.beginObject().key("name").value(group).key("count").value(count);
        j.key("icon").value(icon == app_.groupIcons().end() ? "" : icon->second).endObject();
    }
    j.endArray();
    j.key("deleted").stringArray(app_.deletedIngredients());
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::adminSaveIngredient(const HttpRequest& r) {
    if (!can(Perm::EditIngredients)) return errorResponse("You may not change ingredients.", 403);
    std::string isNew = r.param("isNew");
    if (isNew != "1" && isNew != "0") return errorResponse("isNew must be 1 or 0.");
    Ingredient ing;
    ing.name = normalizeName(r.param("name"));
    ing.category = normalizeName(r.param("category"));
    ing.buyUnit = trim(r.param("unit"));
    ing.icon = trim(r.param("icon"));
    std::string staple = r.param("staple", "0");
    if (staple != "1" && staple != "0") return errorResponse("staple must be 1 or 0.");
    ing.staple = staple == "1";
    if (!parseInt(trim(r.param("price")), ing.priceUzs)) return errorResponse("Price must be a whole number of so'm.");
    // Other names: comma separated; empty ones, repeats and the name itself are dropped.
    for (const std::string& raw : split(r.param("aliases"), ',')) {
        std::string alias = normalizeName(raw);
        if (alias.empty() || alias == ing.name) continue;
        if (std::find(ing.aliases.begin(), ing.aliases.end(), alias) == ing.aliases.end()) ing.aliases.push_back(alias);
    }
    std::vector<std::string> problems = app_.saveIngredient(ing, isNew == "1");
    if (!problems.empty()) {
        JsonWriter j;
        j.beginObject().key("error").value(problems[0]).key("errors").stringArray(problems).endObject();
        return jsonResponse(j, 400);
    }
    audit_.add(currentUser_, isNew == "1" ? "add-ingredient" : "edit-ingredient", ing.name);
    return okResponse(isNew == "1" ? "Ingredient added." : "Ingredient saved.");
}

HttpResponse Api::adminIngredientAction(const HttpRequest& r) {
    if (!can(Perm::EditIngredients)) return errorResponse("You may not change ingredients.", 403);
    std::string name = normalizeName(r.param("name"));
    bool reset = r.path == "/api/admin/ingredients/reset";
    std::string problem = reset ? app_.resetIngredient(name) : app_.deleteIngredient(name);
    if (!problem.empty()) return errorResponse(problem, 400);
    audit_.add(currentUser_, reset ? "reset-ingredient" : "delete-ingredient", name);
    return okResponse(reset ? "Ingredient is back as shipped." : "Ingredient removed.");
}

HttpResponse Api::adminGroup(const HttpRequest& r) {
    if (!can(Perm::EditIngredients)) return errorResponse("You may not change ingredients.", 403);
    std::string group = normalizeName(r.param("group"));
    bool rename = r.path == "/api/admin/groups/rename";
    std::string problem = rename ? app_.renameGroup(group, r.param("to")) : app_.setGroupIcon(group, r.param("icon"));
    if (!problem.empty()) return errorResponse(problem, 400);
    audit_.add(currentUser_, rename ? "rename-group" : "group-icon", group + (rename ? " -> " + normalizeName(r.param("to")) : ""));
    return okResponse(rename ? "Group renamed." : "Group emoji saved.");
}
