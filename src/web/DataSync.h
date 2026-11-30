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
#include <vector>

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
    // One line for the owner's admin page. Starts with "OK" when the last upload worked.
    std::string status() const;
    // Commits the state folder and uploads it now. If the backup moved on meanwhile (during a deploy the old
    // server uploads its last changes AFTER the new one downloaded), both versions are merged first.
    // Public so the tests can call it.
    bool pushNow(Api& api);

private:
    std::string stateDir_;
    std::string repoUrl_;
    std::atomic<bool> changed_{false};
    bool unpushed_ = false;           // a commit exists that could not be uploaded yet
    std::string startupMessage_;      // what pullAtStartup() reported
    std::atomic<long long> lastUpload_{0}; // unix time of the last successful upload (0 = none yet)
    std::atomic<bool> lastUploadFailed_{false};
    mutable std::string lastError_;   // git's message for the last failed command (token hidden)
    std::string reportedError_;       // last error printed, so the log is not flooded
    bool run(const std::string& gitArguments) const; // runs "git -C <state> ...", remembers the error
    std::string pullFromRepository();
};

// Replaces the token from the repository address with *** and keeps the last few lines,
// so git's error messages can be printed in the server log safely.
std::string redactSecrets(const std::string& text, const std::string& repoUrl);

#endif
