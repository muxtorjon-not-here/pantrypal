// Community.cpp - likes, comments and the community ranking.
#include "Community.h"
#include "StringUtils.h"

#include <algorithm>
#include <cmath>
#include <fstream>

// ======================= votes =======================

bool CommunityBook::vote(const std::string& recipeId, const std::string& username, int value) {
    if (recipeId.empty() || username.empty() || value < -1 || value > 1) return false;
    if (value == 0) votes_[recipeId].erase(username);
    else votes_[recipeId][username] = value;
    return true;
}

int CommunityBook::voteOf(const std::string& recipeId, const std::string& username) const {
    auto r = votes_.find(recipeId);
    if (r == votes_.end()) return 0;
    auto u = r->second.find(username);
    return u == r->second.end() ? 0 : u->second;
}

int CommunityBook::likes(const std::string& recipeId) const {
    auto r = votes_.find(recipeId);
    if (r == votes_.end()) return 0;
    int n = 0;
    for (const auto& pair : r->second) n += pair.second > 0 ? 1 : 0;
    return n;
}

int CommunityBook::dislikes(const std::string& recipeId) const {
    auto r = votes_.find(recipeId);
    if (r == votes_.end()) return 0;
    int n = 0;
    for (const auto& pair : r->second) n += pair.second < 0 ? 1 : 0;
    return n;
}

// ======================= comments =======================

// Number of letters (not bytes): Russian letters take 2 bytes in UTF-8 but count as one character.
static int characterCount(const std::string& text) {
    int n = 0;
    for (unsigned char c : text) {
        if ((c & 0xC0) != 0x80) n++; // continuation bytes look like 10xxxxxx
    }
    return n;
}

std::string CommunityBook::addComment(const std::string& recipeId, const std::string& username, const std::string& text,
                                      int stars, long long now, Comment& added) {
    std::string clean = trim(text);
    if (clean.empty()) return "Please write a comment first.";
    if (characterCount(clean) > MAX_COMMENT_CHARS)
        return "A comment can be at most " + std::to_string(MAX_COMMENT_CHARS) + " characters.";
    for (unsigned char c : clean) {
        // New lines are fine; other control characters (bell, escape...) are not text.
        if (c < 32 && c != '\n' && c != '\r' && c != '\t') return "The comment contains characters that are not allowed.";
    }
    if (stars < 0 || stars > 5) return "Stars must be 1 to 5.";
    if (commentCount(recipeId) >= MAX_COMMENTS_PER_RECIPE) return "This recipe has too many comments already.";

    Comment c;
    c.id = nextId_++;
    c.recipeId = recipeId;
    c.author = username;
    c.time = now;
    c.stars = stars;
    c.text = clean;
    comments_.push_back(c);
    added = c;
    return "";
}

const Comment* CommunityBook::findComment(int id) const {
    for (const Comment& c : comments_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

bool CommunityBook::removeComment(int id) {
    for (size_t i = 0; i < comments_.size(); i++) {
        if (comments_[i].id == id) {
            comments_.erase(comments_.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

std::vector<Comment> CommunityBook::commentsFor(const std::string& recipeId) const {
    std::vector<Comment> result;
    for (auto it = comments_.rbegin(); it != comments_.rend(); ++it) { // backwards = newest first
        if (it->recipeId == recipeId) result.push_back(*it);
    }
    return result;
}

int CommunityBook::commentCount(const std::string& recipeId) const {
    int n = 0;
    for (const Comment& c : comments_) n += c.recipeId == recipeId ? 1 : 0;
    return n;
}

void CommunityBook::removeRecipe(const std::string& recipeId) {
    votes_.erase(recipeId);
    comments_.erase(std::remove_if(comments_.begin(), comments_.end(),
                                   [&](const Comment& c) { return c.recipeId == recipeId; }),
                    comments_.end());
}

void CommunityBook::removeUser(const std::string& username) {
    for (auto& recipe : votes_) recipe.second.erase(username);
    comments_.erase(std::remove_if(comments_.begin(), comments_.end(),
                                   [&](const Comment& c) { return c.author == username; }),
                    comments_.end());
}

// ======================= files =======================

// A comment may contain '|', new lines and backslashes, but one comment must stay on one line of the file:
// "\" is written as "\\" and a new line as "\n".
static std::string escapeLine(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c != '\r') out += c;
    }
    return out;
}

static std::string unescapeLine(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            i++;
            out += text[i] == 'n' ? '\n' : text[i];
        } else {
            out += text[i];
        }
    }
    return out;
}

// community_votes.txt:    recipe id | username | +1 or -1
// community_comments.txt: id | recipe id | username | time | stars | text   (text is last, so it may hold '|')
bool CommunityBook::save(const std::string& votesPath, const std::string& commentsPath) const {
    std::ofstream votes(votesPath);
    std::ofstream comments(commentsPath);
    if (!votes.is_open() || !comments.is_open()) return false;
    votes << "# recipe id | username | 1 = like, -1 = dislike\n";
    for (const auto& recipe : votes_) {
        for (const auto& user : recipe.second) votes << recipe.first << " | " << user.first << " | " << user.second << "\n";
    }
    comments << "# id | recipe id | username | time (seconds) | stars (0 = plain comment) | text\n";
    for (const Comment& c : comments_) {
        comments << c.id << " | " << c.recipeId << " | " << c.author << " | " << c.time << " | " << c.stars << " | "
                 << escapeLine(c.text) << "\n";
    }
    return true;
}

void CommunityBook::load(const std::string& votesPath, const std::string& commentsPath) {
    votes_.clear();
    comments_.clear();
    nextId_ = 1;
    std::string line;

    std::ifstream votes(votesPath);
    while (std::getline(votes, line)) {
        if (trim(line).empty() || line[0] == '#') continue;
        std::vector<std::string> f = split(line, '|');
        int value = 0;
        if (f.size() == 3 && parseInt(f[2], value)) vote(f[0], f[1], value); // vote() rejects bad values
    }

    std::ifstream comments(commentsPath);
    while (std::getline(comments, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (trim(line).empty() || line[0] == '#') continue;
        // The first five '|' separate the fields; everything after the fifth one is the text.
        std::vector<std::string> f;
        size_t start = 0;
        for (int i = 0; i < 5; i++) {
            size_t bar = line.find('|', start);
            if (bar == std::string::npos) break;
            f.push_back(trim(line.substr(start, bar - start)));
            start = bar + 1;
        }
        if (f.size() != 5) continue;
        Comment c;
        try {
            c.id = std::stoi(f[0]);
            c.time = std::stoll(f[3]);
            c.stars = std::stoi(f[4]);
        } catch (...) {
            continue; // a damaged line is skipped, the rest still loads
        }
        c.recipeId = f[1];
        c.author = f[2];
        c.text = unescapeLine(trim(line.substr(start)));
        if (c.id <= 0 || c.recipeId.empty() || c.author.empty() || c.text.empty() || c.stars < 0 || c.stars > 5) continue;
        comments_.push_back(c);
        nextId_ = std::max(nextId_, c.id + 1);
    }
}

// ======================= ranking =======================

double wilsonLowerBound(double positive, double total) {
    if (total <= 0) return 0;
    const double z = 1.96; // 95 % confidence
    double p = positive / total;
    double z2 = z * z;
    double centre = p + z2 / (2 * total);
    double spread = z * std::sqrt((p * (1 - p) + z2 / (4 * total)) / total);
    return (centre - spread) / (1 + z2 / total);
}

double qualityScore(const CommunitySignals& s) {
    double positive = s.likes;
    double total = s.likes + s.dislikes;
    if (s.ratingCount > 0) {
        positive += s.ratingCount * (s.ratingAverage - 1) / 4; // 5 stars -> 1 positive vote, 1 star -> 0
        total += s.ratingCount;
    }
    return wilsonLowerBound(positive, total);
}

double forYouScore(const CommunitySignals& s) {
    double quality = qualityScore(s);                                   // 0 .. 1
    double discussion = 0.05 * std::log10(1.0 + s.comments);            // 10 comments ~ +0.05
    double freshness = 0.30 * std::exp(-std::max(0, s.ageDays) / 7.0);  // +0.30 today, ~+0.04 after 2 weeks
    double cookNow = 0.25 * std::min(100, std::max(0, s.pantryPercent)) / 100.0;
    // A recipe most people dislike sinks, however new it is.
    double penalty = (s.dislikes > s.likes + 2) ? 0.5 : 1.0;
    return (quality + discussion + freshness + cookNow) * penalty;
}
