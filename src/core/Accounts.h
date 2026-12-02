// Accounts.h
// Everything about people using the website: accounts, roles, login sessions, what moderators may do,
// site-wide settings and the activity log. All checks happen here in C++; the browser only shows the result.
//
// Roles:
//   user       uses PantryPal normally (own pantry, favorites, shopping list, recipes, ratings)
//   moderator  a user with extra rights that the owner chooses (see Permission below)
//   owner      can do everything, including giving and taking roles. There is exactly one owner.
#ifndef PANTRYPAL_ACCOUNTS_H
#define PANTRYPAL_ACCOUNTS_H

#include <map>
#include <string>
#include <vector>

enum class Role { User, Moderator, Owner };
std::string roleName(Role role);                          // "user", "moderator", "owner"
bool parseRole(const std::string& text, Role& role);      // false for unknown names

// ---------------- permissions ----------------
// Things a moderator can be allowed to do. The owner always has all of them.
namespace Perm {
const std::string EditRecipes = "edit_recipes";         // change any recipe's text, steps, timers, YouTube link
const std::string EditMedia = "edit_media";             // upload / remove dish photos and step videos
const std::string ModerateRecipes = "moderate_recipes"; // delete any recipe (built-in ones too)
const std::string ViewUsers = "view_users";             // see the list of users and their activity
const std::string BanUsers = "ban_users";               // block / unblock normal users
const std::string Announce = "announce";                // change the banner shown to everyone
const std::string SendEmail = "send_email";             // send a newsletter email to all users
const std::string EditIngredients = "edit_ingredients"; // add, change and remove ingredients and their groups
}  // namespace Perm
const std::vector<std::string>& allPermissions();
std::string permissionLabel(const std::string& permission); // human text for the admin page

// ---------------- accounts ----------------
struct Account {
    std::string username;      // 3-20 characters: a-z, 0-9, _ (also used as the user's data folder name)
    std::string displayName;   // shown on the site
    Role role = Role::User;
    std::string salt;          // random, different for every account
    std::string passwordHash;  // PBKDF2(password, salt) - the password itself is never stored
    std::string created;       // YYYY-MM-DD
    std::string lastLogin;     // YYYY-MM-DD or ""
    bool banned = false;
    bool mustChangePassword = false; // after the owner resets a password or a generated owner password
    std::string email;          // lowercase, "" = none given yet (older accounts)
    bool emailVerified = false; // the user clicked the link we emailed them (or signed in with Google)
    std::string googleId;       // Google's id for this person ("sub"), "" = never used Google sign-in
    bool newsletter = true;     // wants update emails (new recipes, news). Every email has an unsubscribe link.
    // Accounts created with Google have no password until the user sets one.
    bool hasPassword() const { return !passwordHash.empty(); }
};

// Each check returns "" when the value is fine, otherwise a message for the user.
std::string checkUsername(const std::string& username);
std::string checkDisplayName(const std::string& displayName);
std::string checkPassword(const std::string& password, const std::string& username);
// A simple, strict email check (name@domain.tld, no spaces, max 100 characters). Expects normalizeEmail() first.
std::string checkEmail(const std::string& email);
std::string normalizeEmail(const std::string& text); // trimmed + lowercase
// Lowercase + trimmed, so "Ali " and "ali" are the same account.
std::string normalizeUsername(const std::string& text);

class AccountStore {
public:
    // Creates an account after checking every field. Returns "" on success, else the problem.
    std::string create(const std::string& username, const std::string& displayName, const std::string& password,
                       Role role, const std::string& today);
    Account* find(const std::string& username);
    Account* findByEmail(const std::string& email);
    Account* findByGoogleId(const std::string& googleId);
    // Turns "Ali.Valiyev@gmail.com" into a free username like "ali_valiyev" (or "ali_valiyev2").
    std::string freeUsernameFor(const std::string& email) const;
    const Account* find(const std::string& username) const;
    bool verifyPassword(const Account& account, const std::string& password) const;
    void setPassword(Account& account, const std::string& password);
    // Creates an account that signs in with Google only (no password yet). Returns "" or the problem.
    std::string createWithGoogle(const std::string& username, const std::string& displayName, const std::string& email,
                                 const std::string& googleId, const std::string& today);
    bool remove(const std::string& username);
    const Account* owner() const;
    int countWithRole(Role role) const;
    const std::vector<Account>& all() const { return accounts_; }

    bool save(const std::string& path) const;
    bool load(const std::string& path);
    // Fewer rounds make the tests fast; real accounts always use PASSWORD_HASH_ROUNDS.
    void setHashRoundsForTesting(int rounds) { rounds_ = rounds; }

private:
    std::vector<Account> accounts_;
    int rounds_ = 20000; // same as PASSWORD_HASH_ROUNDS
};

// ---------------- login protection ----------------
// After MAX_LOGIN_FAILURES wrong passwords in a row an account is locked for LOGIN_LOCK_SECONDS,
// so nobody can try thousands of passwords. The lock is per account AND per network address (the API passes
// "username|ip" as the key), so a stranger typing wrong passwords cannot lock the real owner out.
const int MAX_LOGIN_FAILURES = 5;
const long long LOGIN_LOCK_SECONDS = 5 * 60;

class LoginGuard {
public:
    // Seconds left until 'username' may try again (0 = may try now).
    long long lockedFor(const std::string& username, long long now) const;
    void recordFailure(const std::string& username, long long now);
    void recordSuccess(const std::string& username);

private:
    struct Entry { int failures = 0; long long lockedUntil = 0; };
    std::map<std::string, Entry> entries_;
};

// ---------------- sessions ----------------
// A session is created when someone logs in. The browser keeps the random token in a cookie;
// we only store a hash of it, so the sessions file alone cannot be used to log in.
const long long SESSION_SECONDS_SHORT = 24LL * 60 * 60;       // "remember me" not ticked: 1 day
const long long SESSION_SECONDS_LONG = 30LL * 24 * 60 * 60;   // "remember me": 30 days

struct Session {
    std::string username;
    long long expires = 0;   // unix time in seconds
    bool staffMode = false;  // owner / moderator: true = "owner mode" (admin tools), false = normal user mode
};

class SessionStore {
public:
    // Returns the new token for the cookie.
    std::string create(const std::string& username, long long now, long long lifetimeSeconds);
    Session* find(const std::string& token, long long now);
    void remove(const std::string& token);
    void removeUser(const std::string& username); // logs a user out everywhere (ban, delete, password change)
    void removeExpired(long long now);
    size_t size() const { return sessions_.size(); }

    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    std::map<std::string, Session> sessions_; // key = hex SHA-256 of the token
};

// ---------------- site settings ----------------
struct SiteSettings {
    std::string announcement;     // banner shown to everyone ("" = none)
    bool signupsOpen = true;      // the owner can close registration
    std::vector<std::string> moderatorPermissions = {Perm::EditRecipes, Perm::ModerateRecipes, Perm::ViewUsers,
                                                     Perm::BanUsers};

    bool save(const std::string& path) const;
    bool load(const std::string& path);
};

// What a person may do. Owner: everything. Moderator: the permissions the owner chose. User: nothing extra.
bool hasPermission(const Account& account, const SiteSettings& site, const std::string& permission);
std::vector<std::string> permissionsOf(const Account& account, const SiteSettings& site);
bool isStaff(const Account& account); // owner or moderator

// ---------------- activity log ----------------
// One line per important action (logins, role changes, recipe edits...), shown to the owner.
struct AuditEntry {
    std::string when;    // "2026-11-19 14:03"
    std::string who;
    std::string action;  // "role", "ban", "edit-recipe", ...
    std::string detail;
};

class AuditLog {
public:
    void setFile(const std::string& path) { path_ = path; }
    // Adds an entry and appends it to the file straight away.
    void add(const std::string& who, const std::string& action, const std::string& detail);
    bool load();
    const std::vector<AuditEntry>& entries() const { return entries_; } // oldest first

private:
    std::string path_;
    std::vector<AuditEntry> entries_;
    static const size_t KEEP_IN_MEMORY = 500;
};

long long nowSeconds();
std::string nowStamp(); // "YYYY-MM-DD HH:MM" in local time

#endif
