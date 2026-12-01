// CommunityApi.cpp
// The community pages: recipes shared by users, ranked by CommunityBook's scores (src/core/Community.cpp),
// likes / dislikes, comments and star reviews. Every value from the browser is checked here or in the core.
#include "Api.h"
#include "../core/StringUtils.h"

#include <algorithm>

// Seconds to wait between two comments, so nobody can fill a recipe page with spam.
const long long COMMENT_PAUSE_SECONDS = 15;

void Api::writeComment(JsonWriter& j, const Comment& c) {
    j.beginObject();
    j.key("id").value(c.id);
    j.key("recipeId").value(c.recipeId);
    j.key("author").value(c.author);
    j.key("authorName").value(displayNameOf(c.author));
    j.key("time").value(c.time);
    j.key("stars").value(c.stars);
    j.key("text").value(c.text);
    j.key("mine").value(!currentUser_.empty() && c.author == currentUser_);
    j.key("canDelete").value(!currentUser_.empty() && (c.author == currentUser_ || can(Perm::ModerateRecipes)));
    j.endObject();
}

HttpResponse Api::communityList(const HttpRequest& request) {
    std::string sort = request.param("sort", "foryou");
    if (sort != "foryou" && sort != "top" && sort != "new" && sort != "discussed")
        return errorResponse("Unknown order. Use foryou, top, new or discussed.");
    std::string search = normalizeName(request.param("search"));
    if (search.size() > 60) return errorResponse("Search text is too long.");

    struct Ranked {
        MatchResult match;
        double score;
        std::string created;
        int comments;
    };
    std::vector<Ranked> list;
    std::string today = app_.today();
    for (const Recipe& recipe : app_.recipes.all()) {
        if (!recipe.userCreated) continue;
        if (recipe.hidden && !canSeeHidden()) continue;
        if (!search.empty()) {
            std::string haystack = normalizeName(recipe.name + " " + recipe.description + " " + join(recipe.tags, " ") +
                                                 " " + displayNameOf(recipe.author));
            if (haystack.find(search) == std::string::npos) continue;
        }
        CommunitySignals s;
        s.likes = app_.community.likes(recipe.id);
        s.dislikes = app_.community.dislikes(recipe.id);
        s.ratingCount = app_.ratings.count(recipe.id);
        s.ratingAverage = app_.ratings.average(recipe.id);
        s.comments = app_.community.commentCount(recipe.id);
        // Recipes shared before we kept a date count as a month old.
        s.ageDays = recipe.created.empty() ? 30 : std::max(0, daysBetween(recipe.created, today));
        Ranked r{app_.evaluate(recipe), 0, recipe.created, s.comments};
        s.pantryPercent = r.match.percent;
        r.score = sort == "top" ? qualityScore(s) : forYouScore(s);
        list.push_back(r);
    }

    std::stable_sort(list.begin(), list.end(), [&](const Ranked& a, const Ranked& b) {
        if (sort == "new" && a.created != b.created) return a.created > b.created; // "YYYY-MM-DD" sorts as text
        if (sort == "discussed" && a.comments != b.comments) return a.comments > b.comments;
        return a.score > b.score;
    });

    JsonWriter j;
    j.beginObject();
    j.key("sort").value(sort);
    j.key("count").value(static_cast<int>(list.size()));
    j.key("recipes").beginArray();
    for (const Ranked& r : list) writeRecipeSummary(j, r.match);
    j.endArray();
    // The JSON writer has no decimals, so the scores are sent in thousandths (shown on hover, for curious users).
    j.key("scores").beginArray();
    for (const Ranked& r : list) j.value(static_cast<int>(r.score * 1000 + 0.5));
    j.endArray();
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::communityComments(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    JsonWriter j;
    j.beginObject();
    j.key("comments").beginArray();
    for (const Comment& c : app_.community.commentsFor(recipe->id)) writeComment(j, c);
    j.endArray();
    j.key("likes").value(app_.community.likes(recipe->id));
    j.key("dislikes").value(app_.community.dislikes(recipe->id));
    j.key("myVote").value(app_.community.voteOf(recipe->id, currentUser_));
    j.key("canVote").value(!currentUser_.empty() && recipe->author != currentUser_);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::communityVote(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    if (recipe->author == currentUser_) return errorResponse("You cannot vote for your own recipe.", 403);
    int value = 0;
    if (!parseInt(request.param("value"), value) || value < -1 || value > 1)
        return errorResponse("Vote must be 1 (like), -1 (dislike) or 0 (take it back).");
    app_.community.vote(recipe->id, currentUser_, value);
    app_.saveCommunity();
    JsonWriter j;
    j.beginObject();
    j.key("likes").value(app_.community.likes(recipe->id));
    j.key("dislikes").value(app_.community.dislikes(recipe->id));
    j.key("myVote").value(value);
    j.endObject();
    return jsonResponse(j);
}

HttpResponse Api::communityComment(const HttpRequest& request) {
    const Recipe* recipe = visibleRecipe(request.param("id"));
    if (recipe == nullptr) return errorResponse("Recipe not found.", 404);
    int stars = 0;
    if (!parseInt(request.param("stars", "0"), stars) || stars < 0 || stars > 5) return errorResponse("Stars must be 1 to 5.");
    if (stars > 0 && recipe->author == currentUser_) return errorResponse("You cannot review your own recipe.", 403);
    long long now = nowSeconds();
    long long& last = lastComment_[currentUser_];
    if (now - last < COMMENT_PAUSE_SECONDS) return errorResponse("Please wait a few seconds before writing again.", 429);

    Comment added;
    std::string problem = app_.community.addComment(recipe->id, currentUser_, request.param("text"), stars, now, added);
    if (!problem.empty()) return errorResponse(problem);
    last = now;
    if (stars > 0) {
        app_.ratings.rate(recipe->id, currentUser_, stars); // a review also counts as the user's star rating
        app_.saveRatings();
    }
    app_.saveCommunity();

    JsonWriter j;
    j.beginObject();
    j.key("comment");
    writeComment(j, added);
    j.key("ratingTenths").value(static_cast<int>(app_.ratings.average(recipe->id) * 10 + 0.5));
    j.key("ratingCount").value(app_.ratings.count(recipe->id));
    j.key("myRating").value(app_.ratings.ratingOf(recipe->id, currentUser_));
    j.endObject();
    return jsonResponse(j, 201);
}

HttpResponse Api::communityDeleteComment(const HttpRequest& request) {
    int id = 0;
    if (!parseInt(request.param("commentId"), id)) return errorResponse("Missing comment.");
    const Comment* comment = app_.community.findComment(id);
    if (comment == nullptr) return errorResponse("Comment not found.", 404);
    bool own = comment->author == currentUser_;
    if (!own && !can(Perm::ModerateRecipes)) return errorResponse("You may only delete your own comments.", 403);
    if (!own) audit_.add(currentUser_, "delete-comment", comment->author + " on " + comment->recipeId + ": " + comment->text.substr(0, 60));
    app_.community.removeComment(id);
    app_.saveCommunity();
    return okResponse("Comment deleted.");
}
