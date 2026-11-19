// DataSync.h
// Keeps the website's data (accounts, pantries, recipes, uploads) safe on free hosting.
// Free servers such as Render's free plan forget every file when they restart, so the server copies
// its state folder to a private GitHub repository with the normal 'git' program:
//   - at start-up it downloads the latest copy,
//   - after changes it uploads them (at most every few seconds, and once more when the server stops).
// It is switched on by setting PANTRYPAL_SYNC_REPO to a repository address that contains an access token,
// e.g. https://x-access-token:<token>@github.com/<you>/pantrypal-data.git
#ifndef PANTRYPAL_DATA_SYNC_H
#define PANTRYPAL_DATA_SYNC_H

#include <atomic>
#include <string>

class Api;

class DataSync {
public:
    DataSync(const std::string& stateDir, const std::string& repoUrl);
    bool enabled() const { return !repoUrl_.empty(); }

    // Downloads the saved data into the state folder. Call before loading anything.
    std::string pullAtStartup();
    // Starts a background thread that uploads changes every 'intervalSeconds' and when the server stops.
    void startBackground(Api& api, int intervalSeconds);
    void markChanged() { changed_ = true; }

private:
    std::string stateDir_;
    std::string repoUrl_;
    std::atomic<bool> changed_{false};
    bool run(const std::string& gitArguments) const; // runs "git -C <state> ..." without printing anything
    bool pushNow(Api& api);
};

#endif
