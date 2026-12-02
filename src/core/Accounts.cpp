// Accounts.cpp - accounts, sessions, permissions, site settings and the activity log.
#include "Accounts.h"
#include "Security.h"
#include "StringUtils.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>

// ---------------- roles and permissions ----------------

std::string roleName(Role role) {
    switch (role) {
        case Role::Owner: return "owner";
        case Role::Moderator: return "moderator";
        default: return "user";
    }
}

bool parseRole(const std::string& text, Role& role) {
    std::string t = toLower(trim(text));
    if (t == "owner") role = Role::Owner;
    else if (t == "moderator") role = Role::Moderator;
    else if (t == "user") role = Role::User;
    else return false;
    return true;
}

const std::vector<std::string>& allPermissions() {
    static const std::vector<std::string> all = {Perm::EditRecipes, Perm::EditMedia, Perm::ModerateRecipes,
                                                 Perm::ViewUsers, Perm::BanUsers, Perm::Announce,
                                                 Perm::SendEmail, Perm::EditIngredients};
    return all;
}

std::string permissionLabel(const std::string& p) {
    if (p == Perm::EditRecipes) return "Edit recipes (text, steps, timers, YouTube links)";
    if (p == Perm::EditMedia) return "Upload and remove photos and step videos";
    if (p == Perm::ModerateRecipes) return "Delete recipes (built-in and added by users)";
    if (p == Perm::ViewUsers) return "See the user list and activity";
    if (p == Perm::BanUsers) return "Block and unblock normal users";
    if (p == Perm::Announce) return "Change the announcement banner";
    if (p == Perm::SendEmail) return "Send update emails to all users";
    if (p == Perm::EditIngredients) return "Add, change and remove ingredients, their emojis and groups";
    return p;
}

bool isStaff(const Account& account) { return account.role == Role::Owner || account.role == Role::Moderator; }

bool hasPermission(const Account& account, const SiteSettings& site, const std::string& permission) {
    if (account.banned) return false;
    if (account.role == Role::Owner) return true;
    if (account.role != Role::Moderator) return false;
    const std::vector<std::string>& list = site.moderatorPermissions;
    return std::find(list.begin(), list.end(), permission) != list.end();
}

std::vector<std::string> permissionsOf(const Account& account, const SiteSettings& site) {
    std::vector<std::string> result;
    for (const std::string& p : allPermissions()) {
        if (hasPermission(account, site, p)) result.push_back(p);
    }
    return result;
}

// ---------------- validation ----------------

std::string normalizeUsername(const std::string& text) { return toLower(trim(text)); }

std::string checkUsername(const std::string& username) {
    if (username.size() < 3) return "Username must have at least 3 characters.";
    if (username.size() > 20) return "Username can have at most 20 characters.";
    for (char c : username) {
        // Only safe characters: the username is also the name of the user's data folder.
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_'))
            return "Username may only use letters a-z, digits and _ (no spaces).";
    }
    if (!std::islower(static_cast<unsigned char>(username[0]))) return "Username must start with a letter.";
    return "";
}

std::string checkDisplayName(const std::string& displayName) {
    std::string name = trim(displayName);
    if (name.empty()) return "Please enter your name.";
    if (name.size() > 40) return "Name can have at most 40 characters.";
    for (char c : name) {
        // '|' separates fields in accounts.txt, '<' '>' have no place in a name.
        if (c == '|' || c == '<' || c == '>' || c == '\n' || c == '\r') return "Name contains a character that is not allowed.";
    }
    return "";
}

std::string checkPassword(const std::string& password, const std::string& username) {
    if (password.size() < 8) return "Password must have at least 8 characters.";
    if (password.size() > 128) return "Password is too long (max 128 characters).";
    bool letter = false, digit = false;
    for (char c : password) {
        if (std::isalpha(static_cast<unsigned char>(c))) letter = true;
        if (std::isdigit(static_cast<unsigned char>(c))) digit = true;
    }
    if (!letter || !digit) return "Password must contain at least one letter and one digit.";
    if (!username.empty() && containsText(password, username)) return "Password must not contain your username.";
    return "";
}

std::string normalizeEmail(const std::string& text) { return toLower(trim(text)); }

std::string checkEmail(const std::string& email) {
    if (email.empty()) return "Please enter your email address.";
    if (email.size() > 100) return "Email address is too long (max 100 characters).";
    size_t at = email.find('@');
    if (at == std::string::npos || at == 0 || email.find('@', at + 1) != std::string::npos)
        return "Please enter a valid email address, like name@gmail.com.";
    std::string domain = email.substr(at + 1);
    size_t dot = domain.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 2 > domain.size() || domain.find("..") != std::string::npos)
        return "Please enter a valid email address, like name@gmail.com.";
    for (char c : email) {
        unsigned char u = static_cast<unsigned char>(c);
        // Only plain characters: the address is written into accounts.txt and into the email we send.
        bool ok = std::isalnum(u) || c == '@' || c == '.' || c == '_' || c == '-' || c == '+';
        if (!ok) return "Email address contains a character that is not allowed.";
    }
    return "";
}

// ---------------- accounts ----------------

// Stored as "<rounds>$<hex hash>" so the number of rounds can be raised later without breaking old accounts.
static std::string hashPassword(const std::string& password, const std::string& salt, int rounds) {
    return std::to_string(rounds) + "$" + pbkdf2Sha256Hex(password, salt, rounds);
}

std::string AccountStore::create(const std::string& rawUsername, const std::string& displayName,
                                 const std::string& password, Role role, const std::string& today) {
    std::string username = normalizeUsername(rawUsername);
    std::string problem = checkUsername(username);
    if (problem.empty()) problem = checkDisplayName(displayName);
    if (problem.empty()) problem = checkPassword(password, username);
    if (!problem.empty()) return problem;
    if (find(username) != nullptr) return "That username is already taken.";
    if (role == Role::Owner && owner() != nullptr) return "There is already an owner.";

    Account account;
    account.username = username;
    account.displayName = trim(displayName);
    account.role = role;
    account.created = today;
    setPassword(account, password);
    accounts_.push_back(account);
    return "";
}

Account* AccountStore::findByEmail(const std::string& email) {
    std::string key = normalizeEmail(email);
    if (key.empty()) return nullptr;
    for (Account& a : accounts_) {
        if (a.email == key) return &a;
    }
    return nullptr;
}

Account* AccountStore::findByGoogleId(const std::string& googleId) {
    if (googleId.empty()) return nullptr;
    for (Account& a : accounts_) {
        if (a.googleId == googleId) return &a;
    }
    return nullptr;
}

std::string AccountStore::freeUsernameFor(const std::string& email) const {
    // Keep a-z, 0-9 and _ from the part before '@' ("ali.valiyev" -> "ali_valiyev").
    std::string base;
    for (char c : email.substr(0, email.find('@'))) {
        unsigned char u = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(c)));
        if (std::islower(u) || std::isdigit(u)) base += static_cast<char>(u);
        else if (!base.empty() && base.back() != '_') base += '_';
    }
    while (!base.empty() && base.back() == '_') base.pop_back();
    if (base.empty() || !std::islower(static_cast<unsigned char>(base[0]))) base = "cook" + base;
    if (base.size() < 3) base += "cook";
    if (base.size() > 16) base = base.substr(0, 16);
    // Add 2, 3, 4... until the name is free.
    std::string candidate = base;
    for (int n = 2; find(candidate) != nullptr; n++) candidate = base + std::to_string(n);
    return candidate;
}

std::string AccountStore::createWithGoogle(const std::string& username, const std::string& displayName,
                                           const std::string& email, const std::string& googleId,
                                           const std::string& today) {
    std::string problem = checkUsername(username);
    if (problem.empty()) problem = checkDisplayName(displayName);
    if (problem.empty()) problem = checkEmail(email);
    if (!problem.empty()) return problem;
    if (find(username) != nullptr) return "That username is already taken.";
    Account account;
    account.username = username;
    account.displayName = trim(displayName);
    account.created = today;
    account.email = email;
    account.emailVerified = true; // Google already checked that this address belongs to the person
    account.googleId = googleId;
    accounts_.push_back(account);  // no salt/hash: the user can add a password later on the account page
    return "";
}

Account* AccountStore::find(const std::string& username) {
    std::string key = normalizeUsername(username);
    for (Account& a : accounts_) {
        if (a.username == key) return &a;
    }
    return nullptr;
}

const Account* AccountStore::find(const std::string& username) const {
    return const_cast<AccountStore*>(this)->find(username);
}

bool AccountStore::verifyPassword(const Account& account, const std::string& password) const {
    if (!account.hasPassword()) return false; // Google-only account
    size_t dollar = account.passwordHash.find('$');
    int rounds = 0;
    if (dollar == std::string::npos || !parseInt(account.passwordHash.substr(0, dollar), rounds) || rounds < 1) return false;
    return constantTimeEquals(hashPassword(password, account.salt, rounds), account.passwordHash);
}

void AccountStore::setPassword(Account& account, const std::string& password) {
    account.salt = randomHex(16);
    account.passwordHash = hashPassword(password, account.salt, rounds_);
}

bool AccountStore::remove(const std::string& username) {
    std::string key = normalizeUsername(username);
    for (size_t i = 0; i < accounts_.size(); i++) {
        if (accounts_[i].username == key) {
            accounts_.erase(accounts_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

const Account* AccountStore::owner() const {
    for (const Account& a : accounts_) {
        if (a.role == Role::Owner) return &a;
    }
    return nullptr;
}

int AccountStore::countWithRole(Role role) const {
    int n = 0;
    for (const Account& a : accounts_) {
        if (a.role == role) n++;
    }
    return n;
}

// accounts.txt: username | name | role | salt | hash | created | last login | banned | must change password
//               | email | email verified | google id | newsletter
// (older files have only the first 9 fields; the email fields are then empty)
bool AccountStore::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal accounts. Passwords are stored only as salted PBKDF2-SHA256 hashes.\n";
    file << "# username | name | role | salt | hash | created | last login | banned | must change password"
            " | email | email verified | google id | newsletter\n";
    for (const Account& a : accounts_) {
        file << a.username << " | " << a.displayName << " | " << roleName(a.role) << " | " << a.salt << " | "
             << a.passwordHash << " | " << a.created << " | " << a.lastLogin << " | " << (a.banned ? 1 : 0) << " | "
             << (a.mustChangePassword ? 1 : 0) << " | " << a.email << " | " << (a.emailVerified ? 1 : 0) << " | "
             << a.googleId << " | " << (a.newsletter ? 1 : 0) << "\n";
    }
    return true;
}

// Splits on '|' and keeps empty fields (split() in StringUtils skips them, but "last login" may be empty).
static std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        size_t bar = line.find('|', start);
        parts.push_back(trim(line.substr(start, bar == std::string::npos ? std::string::npos : bar - start)));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return parts;
}

bool AccountStore::load(const std::string& path) {
    accounts_.clear();
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f = fields(line);
        if (f.size() < 9) continue; // damaged line: skip it instead of crashing
        Account a;
        a.username = normalizeUsername(f[0]);
        a.displayName = f[1];
        if (!parseRole(f[2], a.role) || !checkUsername(a.username).empty() || find(a.username) != nullptr) continue;
        a.salt = f[3];
        a.passwordHash = f[4];
        a.created = f[5];
        a.lastLogin = f[6];
        a.banned = f[7] == "1";
        a.mustChangePassword = f[8] == "1";
        if (f.size() >= 13) {
            a.email = checkEmail(normalizeEmail(f[9])).empty() ? normalizeEmail(f[9]) : "";
            a.emailVerified = !a.email.empty() && f[10] == "1";
            a.googleId = f[11];
            a.newsletter = f[12] != "0";
        }
        if (a.role == Role::Owner && owner() != nullptr) a.role = Role::Moderator; // never two owners
        accounts_.push_back(a);
    }
    return true;
}

// ---------------- login protection ----------------

long long LoginGuard::lockedFor(const std::string& username, long long now) const {
    auto it = entries_.find(normalizeUsername(username));
    if (it == entries_.end() || it->second.lockedUntil <= now) return 0;
    return it->second.lockedUntil - now;
}

void LoginGuard::recordFailure(const std::string& username, long long now) {
    Entry& e = entries_[normalizeUsername(username)];
    e.failures++;
    if (e.failures >= MAX_LOGIN_FAILURES) {
        e.lockedUntil = now + LOGIN_LOCK_SECONDS;
        e.failures = 0;
    }
}

void LoginGuard::recordSuccess(const std::string& username) { entries_.erase(normalizeUsername(username)); }

// ---------------- sessions ----------------

static std::string tokenKey(const std::string& token) { return toHex(sha256(token)); }

std::string SessionStore::create(const std::string& username, long long now, long long lifetimeSeconds) {
    std::string token = randomHex(32);
    Session s;
    s.username = username;
    s.expires = now + lifetimeSeconds;
    sessions_[tokenKey(token)] = s;
    return token;
}

Session* SessionStore::find(const std::string& token, long long now) {
    if (token.size() != 64) return nullptr;
    auto it = sessions_.find(tokenKey(token));
    if (it == sessions_.end()) return nullptr;
    if (it->second.expires <= now) {
        sessions_.erase(it);
        return nullptr;
    }
    return &it->second;
}

void SessionStore::remove(const std::string& token) { sessions_.erase(tokenKey(token)); }

void SessionStore::removeUser(const std::string& username) {
    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (it->second.username == username) it = sessions_.erase(it);
        else ++it;
    }
}

void SessionStore::removeExpired(long long now) {
    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (it->second.expires <= now) it = sessions_.erase(it);
        else ++it;
    }
}

bool SessionStore::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# token hash | username | expires (unix time) | staff mode\n";
    for (const auto& pair : sessions_) {
        file << pair.first << " | " << pair.second.username << " | " << pair.second.expires << " | "
             << (pair.second.staffMode ? 1 : 0) << "\n";
    }
    return true;
}

bool SessionStore::load(const std::string& path) {
    sessions_.clear();
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f = fields(line);
        if (f.size() < 4 || f[0].size() != 64) continue;
        Session s;
        s.username = f[1];
        try {
            s.expires = std::stoll(f[2]);
        } catch (...) {
            continue;
        }
        s.staffMode = f[3] == "1";
        sessions_[f[0]] = s;
    }
    return true;
}

// ---------------- site settings ----------------

bool SiteSettings::save(const std::string& path) const {
    std::ofstream file(path);
    if (!file.is_open()) return false;
    file << "# PantryPal site settings (changed by the owner on the admin page)\n";
    file << "announcement = " << announcement << "\n";
    file << "signupsOpen = " << (signupsOpen ? 1 : 0) << "\n";
    file << "moderatorPermissions = " << join(moderatorPermissions, ", ") << "\n";
    return true;
}

bool SiteSettings::load(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        if (trim(line).empty() || trim(line)[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        if (key == "announcement") announcement = value;
        else if (key == "signupsOpen") signupsOpen = value == "1";
        else if (key == "moderatorPermissions") {
            moderatorPermissions.clear();
            for (const std::string& p : split(value, ',')) {
                const std::vector<std::string>& all = allPermissions();
                if (std::find(all.begin(), all.end(), p) != all.end()) moderatorPermissions.push_back(p);
            }
        }
    }
    return true;
}

// ---------------- activity log ----------------

long long nowSeconds() { return static_cast<long long>(std::time(nullptr)); }

std::string nowStamp() {
    std::time_t t = std::time(nullptr);
    std::tm* local = std::localtime(&t);
    char text[32];
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", local);
    return text;
}

static std::string clean(const std::string& text) {
    std::string out;
    for (char c : text) out += (c == '|' || c == '\n' || c == '\r') ? ' ' : c;
    return trim(out);
}

void AuditLog::add(const std::string& who, const std::string& action, const std::string& detail) {
    AuditEntry e{nowStamp(), clean(who), clean(action), clean(detail)};
    entries_.push_back(e);
    if (entries_.size() > KEEP_IN_MEMORY) entries_.erase(entries_.begin());
    if (path_.empty()) return;
    std::ofstream file(path_, std::ios::app);
    if (file.is_open()) file << e.when << " | " << e.who << " | " << e.action << " | " << e.detail << "\n";
}

bool AuditLog::load() {
    entries_.clear();
    std::ifstream file(path_);
    if (!file.is_open()) return false;
    std::string line;
    while (std::getline(file, line)) {
        std::vector<std::string> f = fields(line);
        if (f.size() < 4) continue;
        entries_.push_back({f[0], f[1], f[2], f[3]});
        if (entries_.size() > KEEP_IN_MEMORY) entries_.erase(entries_.begin());
    }
    return true;
}
