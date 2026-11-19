// DataSync.cpp - backs up the state folder to a private git repository (see DataSync.h).
#include "DataSync.h"
#include "Api.h"

#include <chrono>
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

#ifdef _WIN32
const char* QUIET = " >nul 2>&1";
#else
const char* QUIET = " >/dev/null 2>&1";
#endif
}  // namespace

DataSync::DataSync(const std::string& stateDir, const std::string& repoUrl) : stateDir_(stateDir), repoUrl_(repoUrl) {}

bool DataSync::run(const std::string& gitArguments) const {
    // Output is hidden on purpose: git error messages can contain the repository address with the token.
    std::string command = "git -C \"" + stateDir_ + "\" " + gitArguments + QUIET;
    return std::system(command.c_str()) == 0;
}

std::string DataSync::pullAtStartup() {
    if (!enabled()) return "Cloud backup: off (set PANTRYPAL_SYNC_REPO to keep data when the server restarts).";
    std::error_code ignored;
    std::filesystem::create_directories(stateDir_, ignored);
    // owner_password.txt holds a password, so it never leaves this computer.
    std::ofstream(stateDir_ + "/.gitignore") << "owner_password.txt\n";

    run("init -q");
    run("remote remove origin");
    if (!run("remote add origin \"" + repoUrl_ + "\"")) return "Cloud backup: could not set up git (is git installed?).";
    if (run("fetch -q --depth 1 origin main")) {
        if (!run("reset -q --hard FETCH_HEAD")) return "Cloud backup: download failed; starting with the local files.";
        return "Cloud backup: on. Latest data downloaded from the backup repository.";
    }
    return "Cloud backup: on. The backup repository is empty, the first upload creates it.";
}

bool DataSync::pushNow(Api& api) {
    bool committed = false;
    // Take the snapshot while no request is writing files, so we never upload half a file.
    api.runLocked([&] {
        run("add -A");
        committed = run("-c user.name=PantryPal -c user.email=pantrypal@users.noreply.github.com commit -q -m \"PantryPal data update\"");
    });
    if (!committed) return true; // nothing new
    return run("push -q origin HEAD:main");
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
                    std::cout << "  warning: cloud backup upload failed, will retry\n";
                }
            }
            if (stopping) {
                std::cout << "  Data uploaded. Server stopped.\n";
                std::exit(0);
            }
        }
    }).detach();
}
