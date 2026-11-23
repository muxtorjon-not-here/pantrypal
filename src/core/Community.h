// Community.h
// Everything users do with each other's recipes: likes / dislikes, comments with an optional star review,
// and the ranking that decides which community recipes are shown first.
// Stored in the state folder (shared by all users): community_votes.txt and community_comments.txt.
#ifndef PANTRYPAL_COMMUNITY_H
#define PANTRYPAL_COMMUNITY_H

#include <map>
#include <string>
#include <vector>

struct Comment {
    int id = 0;
    std::string recipeId;
    std::string author;      // username
    long long time = 0;      // seconds since 1970, shown as "2 hours ago"
    int stars = 0;           // 1..5 when the comment is a review, 0 = plain comment
    std::string text;
};

// Limits checked in C++ before a comment is saved.
const int MAX_COMMENT_CHARS = 600;
const int MAX_COMMENTS_PER_RECIPE = 500;

class CommunityBook {
public:
    // ---- likes / dislikes: every user has at most one vote per recipe ----
    // value: +1 = like, -1 = dislike, 0 = take the vote back. False for any other value.
    bool vote(const std::string& recipeId, const std::string& username, int value);
    int voteOf(const std::string& recipeId, const std::string& username) const; // -1, 0 or +1
    int likes(const std::string& recipeId) const;
    int dislikes(const std::string& recipeId) const;

    // ---- comments ----
    // Checks the text (empty, too long, control characters, too many comments) and adds the comment.
    // Returns "" on success (then 'added' is the new comment) or the problem.
    std::string addComment(const std::string& recipeId, const std::string& username, const std::string& text,
                           int stars, long long now, Comment& added);
    const Comment* findComment(int id) const;
    bool removeComment(int id);
    std::vector<Comment> commentsFor(const std::string& recipeId) const; // newest first
    int commentCount(const std::string& recipeId) const;

    // Called when a recipe or an account is deleted.
    void removeRecipe(const std::string& recipeId);
    void removeUser(const std::string& username);

    bool save(const std::string& votesPath, const std::string& commentsPath) const;
    void load(const std::string& votesPath, const std::string& commentsPath);

private:
    std::map<std::string, std::map<std::string, int>> votes_; // recipe id -> (username -> +1 / -1)
    std::vector<Comment> comments_;                            // oldest first (ids grow)
    int nextId_ = 1;
};

// ---------------- ranking ----------------

// Everything the ranking looks at for one recipe.
struct CommunitySignals {
    int likes = 0;
    int dislikes = 0;
    int ratingCount = 0;
    double ratingAverage = 0;  // 1..5, 0 = no ratings
    int comments = 0;
    int ageDays = 0;           // days since the recipe was shared
    int pantryPercent = 0;     // how much of it the viewer can already cook (0..100)
};

// Lower bound of the Wilson score interval (95 %): "at least this share of people like it", taking into
// account how many people voted. 1 like out of 1 scores lower than 90 likes out of 100.
double wilsonLowerBound(double positive, double total);

// "Top": quality only. Likes count as positive votes, dislikes as negative ones, and every star rating
// counts as a partly positive vote (5 stars = 1, 3 stars = 0.5, 1 star = 0).
double qualityScore(const CommunitySignals& s);

// "For you" (the default order): quality + a bonus for discussion + a bonus for new recipes that fades
// over about two weeks (so new recipes get a chance to be seen) + a bonus for recipes the viewer can
// cook with what is already in the pantry.
double forYouScore(const CommunitySignals& s);

#endif
