// DataSync.cpp - backs up the state folder to a private git repository (see DataSync.h).
#include "DataSync.h"
#include "Api.h"

#include <chrono>
#include <ctime>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace {
std::atomic<bool> stopRequested{false};
// The hosting service sends SIGTERM before it stops the server; we upload one last time, then quit.
void onStopSignal(int) { stopRequested = true; }

}  // namespace

std::string redactSecrets(const std::string& text, const std::string& repoUrl) {
    // The secret is the part between "https://" and "@" (e.g. "x-access-token:github_pat_...").
    std::string out = text;
    size_t scheme = repoUrl.find("://");
    size_t at = repoUrl.find('@');
    if (scheme != std::string::npos && at != std::string::npos && at > scheme + 3) {
        std::string userInfo = repoUrl.substr(scheme + 3, at - scheme - 3);
        std::vector<std::string> secrets = {userInfo};
        size_t colon = userInfo.find(':');
        if (colon != std::string::npos && colon + 1 < userInfo.size()) secrets.push_back(userInfo.substr(colon + 1));
        for (const std::string& secret : secrets) {
            for (size_t pos = out.find(secret); pos != std::string::npos; pos = out.find(secret, pos + 3))
                out.replace(pos, secret.size(), "***");
        }
    }
    // Keep the log short: the last few non-empty lines are enough to see the reason.
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < out.size()) {
        size_t end = out.find('\n', start);
        std::string line = out.substr(start, end == std::string::npos ? std::string::npos : end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) lines.push_back(line);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    std::string result;
    for (size_t i = lines.size() > 4 ? lines.size() - 4 : 0; i < lines.size(); i++) result += (result.empty() ? "" : " | ") + lines[i];
    return result;
}

DataSync::DataSync(const std::string& stateDir, const std::string& repoUrl) : stateDir_(stateDir), repoUrl_(repoUrl) {}

bool DataSync::run(const std::string& gitArguments) const {
    // git's messages go to a temporary file (never into the backup). If the command fails we keep them,
    // with the token replaced by ***, so the server log can say why.
    std::string logFile = (std::filesystem::temp_directory_path() / "pantrypal-git.log").string();
    std::string command = "git -C \"" + stateDir_ + "\" " + gitArguments + " > \"" + logFile + "\" 2>&1";
    bool ok = std::system(command.c_str()) == 0;
    if (!ok) {
        std::ifstream file(logFile);
        std::string output((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        lastError_ = redactSecrets(output, repoUrl_);
    }
    std::error_code ignored;
    std::filesystem::remove(logFile, ignored);
    return ok;
}

std::string DataSync::status() const {
    if (!enabled())
        return "Cloud backup is OFF. On free hosting every account and pantry is lost when the server restarts. "
               "Set PANTRYPAL_SYNC_REPO (see README).";
    if (lastUploadFailed_) return "Backup upload FAILS: " + reportedError_ + " (" + startupMessage_ + ")";
    if (lastUpload_ == 0) {
        if (startupMessage_.find("NOT working") != std::string::npos || startupMessage_.find("could not") != std::string::npos)
            return startupMessage_;
        return "OK so far - " + startupMessage_ + " Nothing changed since the start, so nothing was uploaded yet.";
    }
    long long ago = static_cast<long long>(std::time(nullptr)) - lastUpload_;
    return "OK - data last uploaded to the backup repository " + std::to_string(ago / 60) + " minute(s) ago.";
}

std::string DataSync::pullAtStartup() {
    startupMessage_ = pullFromRepository();
    return startupMessage_;
}

std::string DataSync::pullFromRepository() {
    if (!enabled()) return "Cloud backup: off (set PANTRYPAL_SYNC_REPO to keep data when the server restarts).";
    std::error_code ignored;
    std::filesystem::create_directories(stateDir_, ignored);
    // owner_password.txt holds a password, so it never leaves this computer.
    // outbox.txt holds emails with private links (only written while no email service is set up).
    std::ofstream(stateDir_ + "/.gitignore") << "owner_password.txt\noutbox.txt\nguest/\n";

    // The usual mistakes with the address, explained before git gives a cryptic error.
    bool https = repoUrl_.rfind("https://", 0) == 0;
    bool local = repoUrl_.rfind("file://", 0) == 0; // a folder on this computer (used for testing)
    if (!https && !local) return "Cloud backup: PANTRYPAL_SYNC_REPO must start with https:// - backup is NOT working.";
    if (https && repoUrl_.find('@') == std::string::npos)
        return "Cloud backup: PANTRYPAL_SYNC_REPO has no token (expected https://x-access-token:<token>@github.com/...) - backup is NOT working.";
    if (repoUrl_.find('<') != std::string::npos || repoUrl_.find("YOUR_TOKEN") != std::string::npos)
        return "Cloud backup: PANTRYPAL_SYNC_REPO still contains a placeholder instead of the real token - backup is NOT working.";

    run("init -q");
    run("remote remove origin");
    if (!run("remote add origin \"" + repoUrl_ + "\"")) return "Cloud backup: could not set up git: " + lastError_;
    if (run("fetch -q --depth 1 origin main")) {
        if (!run("reset -q --hard FETCH_HEAD")) return "Cloud backup: download failed (" + lastError_ + "); starting with the local files.";
        return "Cloud backup: on. Latest data downloaded from the backup repository.";
    }
    // An empty repository has no "main" yet; anything else (wrong token, wrong name) is a real problem.
    if (lastError_.find("couldn't find remote ref") != std::string::npos)
        return "Cloud backup: on. The backup repository is empty, the first upload creates it.";
    return "Cloud backup: could not reach the backup repository: " + lastError_;
}

bool DataSync::pushNow(Api& api) {
    bool committed = false;
    // Take the snapshot while no request is writing files, so we never upload half a file.
    api.runLocked([&] {
        run("add -A");
        committed = run("-c user.name=PantryPal -c user.email=pantrypal@users.noreply.github.com commit -q -m \"PantryPal data update\"");
    });
    if (!committed && !unpushed_) return true; // nothing new
    // A commit whose upload failed earlier is uploaded now, even if nothing changed since.
    unpushed_ = !run("push -q origin HEAD:main");
    if (unpushed_) {
        // Usually "rejected": the backup has commits we don't have. That happens at every deploy, because
        // Render starts the new server (which downloads the backup) before the old one uploads its last
        // changes. Without this step every later upload would be rejected and the next restart would lose
        // everything since the deploy. So we merge their commits in: files that only one side changed are
        // simply combined (e.g. a photo uploaded on the old server); if both changed the same lines, our
        // newer version wins (-X ours). The merged files on disk are read again at the next restart.
        api.runLocked([&] {
            if (run("fetch -q origin main") &&
                run("-c user.name=PantryPal -c user.email=pantrypal@users.noreply.github.com merge -q --no-edit "
                    "--allow-unrelated-histories -X ours FETCH_HEAD")) {
                unpushed_ = !run("push -q origin HEAD:main");
            } else {
                std::string reason = lastError_;
                run("merge --abort"); // never leave a half-finished merge behind
                lastError_ = reason;  // report why the merge failed, not the abort
            }
        });
    }
    lastUploadFailed_ = unpushed_;
    if (!unpushed_) lastUpload_ = static_cast<long long>(std::time(nullptr));
    return !unpushed_;
}

void DataSync::startBackground(Api& api, int intervalSeconds) {
    if (!enabled()) return;
    std::signal(SIGTERM, onStopSignal);
    std::signal(SIGINT, onStopSignal);
    std::thread([this, &api, intervalSeconds] {
        int waited = 0;
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            waited++;
            bool stopping = stopRequested;
            if ((changed_ && waited >= intervalSeconds) || stopping) {
                waited = 0;
                bool wasChanged = changed_.exchange(false);
                if ((wasChanged || stopping) && !pushNow(api)) {
                    changed_ = true; // try again next time
                    // Print the reason once (not every 15 seconds while it keeps failing).
                    if (lastError_ != reportedError_) {
                        std::cout << "  warning: cloud backup upload failed, will retry. git says: " << lastError_ << "\n";
                        reportedError_ = lastError_;
                    }
                } else if (!unpushed_ && !reportedError_.empty()) {
                    std::cout << "  Cloud backup upload works again.\n";
                    reportedError_.clear();
                }
            }
            if (stopping) {
                std::cout << "  Data uploaded. Server stopped.\n";
                std::exit(0);
            }
        }
    }).detach();
}
