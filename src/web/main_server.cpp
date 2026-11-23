// main_server.cpp - starts the PantryPal website.
//
// Usage:  pantrypal_server [--port 8080] [--host 127.0.0.1] [--data data] [--web web] [--open]
//   --host 0.0.0.0  lets phones on the same Wi-Fi open the site (use the computer's IP address).
//   --open          opens the browser automatically.
#include "../core/PantryPal.h"
#include "../core/StringUtils.h"
#include "Api.h"
#include "DataSync.h"
#include "Http.h"
#include "Outbound.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

// Looks for a folder that contains 'probeFile', starting from the current directory and going up,
// so the program works whether it is started from the project folder or from build/.
static std::string findFolder(const std::string& name, const std::string& probeFile) {
    std::vector<std::string> candidates = {name, "../" + name, "../../" + name};
    for (const std::string& folder : candidates) {
        std::ifstream test(folder + "/" + probeFile);
        if (test.is_open()) return folder;
    }
    return name;
}

static std::string envOr(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value != nullptr && *value != '\0' ? std::string(value) : fallback;
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::cout << std::unitbuf; // print at once: hosting logs (Docker, Render) would otherwise stay empty
    int port = 8080;
    std::string host = "127.0.0.1";
    std::string dataDir = findFolder("data", "ingredients.txt");
    std::string webDir = findFolder("web", "index.html");
    std::string stateDir;  // "" = keep changing files in the data folder
    std::string ownerName = envOr("PANTRYPAL_OWNER_USER", "owner");
    bool openBrowser = false;

    // Hosting services (Render, Railway, ...) tell the program which port to use in $PORT
    // and need the server to listen on every network address.
    if (!envOr("PORT", "").empty()) {
        if (!parseInt(envOr("PORT", ""), port) || port < 1 || port > 65535) {
            std::cerr << "Invalid PORT environment variable.\n";
            return 1;
        }
        host = "0.0.0.0";
    }
    stateDir = envOr("PANTRYPAL_STATE", "");

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--port" && hasValue) {
            if (!parseInt(argv[++i], port) || port < 1 || port > 65535) {
                std::cerr << "Invalid port. Use a number between 1 and 65535.\n";
                return 1;
            }
        } else if (arg == "--host" && hasValue) host = argv[++i];
        else if (arg == "--data" && hasValue) dataDir = argv[++i];
        else if (arg == "--web" && hasValue) webDir = argv[++i];
        else if (arg == "--state" && hasValue) stateDir = argv[++i];
        else if (arg == "--owner" && hasValue) ownerName = argv[++i];
        else if (arg == "--open") openBrowser = true;
        else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: pantrypal_server [--port 8080] [--host 127.0.0.1] [--data data] [--web web]\n"
                         "                        [--state folder] [--owner username] [--open]\n"
                         "Environment: PORT, PANTRYPAL_STATE, PANTRYPAL_OWNER_USER, PANTRYPAL_OWNER_PASSWORD,\n"
                         "             PANTRYPAL_SYNC_REPO (private git repository used as a backup),\n"
                         "             BREVO_API_KEY, MAIL_FROM, MAIL_FROM_NAME (sending emails),\n"
                         "             GOOGLE_CLIENT_ID (Sign in with Google), PANTRYPAL_SITE_URL (address used in emails),\n"
                         "             PANTRYPAL_KEEP_AWAKE=0 (do not ping our own address on Render)\n";
            return 0;
        } else {
            std::cerr << "Unknown option: " << arg << " (try --help)\n";
            return 1;
        }
    }

    std::cout << "========================================\n";
    std::cout << "  PantryPal web server  -  Team Byte Bites\n";
    std::cout << "========================================\n";

    if (stateDir.empty()) stateDir = dataDir;
    // On free hosting the files are lost at every restart: get them back from the backup repository first.
    DataSync sync(stateDir, envOr("PANTRYPAL_SYNC_REPO", ""));
    std::cout << "  " << sync.pullAtStartup() << "\n";

    PantryPalApp app(dataDir, stateDir);
    std::vector<std::string> messages;
    bool loaded = app.load(messages);
    for (const std::string& m : messages) std::cout << "  warning: " << m << "\n";
    if (!loaded) {
        std::cerr << "Could not load the data files from '" << dataDir << "'. Start the server from the project folder.\n";
        return 1;
    }
    std::cout << "  Loaded " << app.catalog.all().size() << " ingredients and " << app.recipes.all().size()
              << " recipes from " << dataDir << "/\n";
    if (stateDir != dataDir) std::cout << "  Changing files (accounts, users, uploads) are kept in " << stateDir << "/\n";

    Api api(app, webDir);
    // Optional outside services. Render sets RENDER_EXTERNAL_URL to the site's public address by itself.
    std::string siteUrl = envOr("PANTRYPAL_SITE_URL", envOr("RENDER_EXTERNAL_URL", ""));
    api.setSiteUrl(siteUrl);
    api.setEmail(envOr("BREVO_API_KEY", ""), envOr("MAIL_FROM", ""), envOr("MAIL_FROM_NAME", "PantryPal"));
    api.setGoogleClientId(envOr("GOOGLE_CLIENT_ID", ""));
    std::cout << "  Email: " << (envOr("BREVO_API_KEY", "").empty() ? "not set up (emails go to outbox.txt)" : "Brevo")
              << ", Google sign-in: " << (envOr("GOOGLE_CLIENT_ID", "").empty() ? "off" : "on") << "\n";
    std::vector<std::string> accountMessages;
    api.loadAccounts(accountMessages);
    for (const std::string& m : accountMessages) std::cout << "  " << m << "\n";
    std::string ownerMessage = api.ensureOwner(ownerName, envOr("PANTRYPAL_OWNER_PASSWORD", ""),
                                               envOr("PANTRYPAL_OWNER_RESET", "") == "1");
    if (!ownerMessage.empty()) std::cout << "  " << ownerMessage << "\n";
    api.setBackupStatus([&sync] { return sync.status(); });
    if (sync.enabled()) {
        api.setChangeListener([&sync] { sync.markChanged(); });
        if (!ownerMessage.empty()) sync.markChanged(); // upload the new owner account
        sync.startBackground(api, 15);
    }

    // If the port is busy, try the next few ports instead of crashing.
    HttpServer server;
    std::string error;
    bool started = false;
    for (int attempt = 0; attempt < 10 && !started; attempt++) {
        started = server.start(host, port + attempt, error);
        if (started) port += attempt;
    }
    if (!started) {
        std::cerr << "Could not start server: " << error << "\n";
        return 1;
    }

    std::string url = "http://" + std::string(host == "0.0.0.0" ? "localhost" : host) + ":" + std::to_string(port);
    std::cout << "\n  Open " << url << " in your browser.\n";
    if (host == "0.0.0.0") {
        // List the real addresses so teammates don't have to look them up with ipconfig.
        std::cout << "  Teammates on the same Wi-Fi can open:\n";
        for (const std::string& ip : localIpAddresses())
            std::cout << "    http://" << ip << ":" << port << "\n";
    }
    std::cout << "  Press Ctrl+C to stop. Your data is saved automatically after every change.\n\n";

    if (openBrowser) {
#ifdef _WIN32
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif __APPLE__
        std::system(("open " + url).c_str());
#else
        if (std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str()) != 0) {
            std::cout << "  (could not open the browser, open the address above yourself)\n";
        }
#endif
    }

    // Render's free plan puts the server to sleep after 15 minutes without visitors, and waking it takes up to
    // a minute. A request to our own public address every 10 minutes counts as a visitor and keeps it awake
    // (one service running all month uses ~744 of the 750 free hours). Turn off with PANTRYPAL_KEEP_AWAKE=0.
    std::string renderUrl = envOr("RENDER_EXTERNAL_URL", "");
    if (!renderUrl.empty() && envOr("PANTRYPAL_KEEP_AWAKE", "1") != "0") {
        std::cout << "  Keep-awake: pinging " << renderUrl << "/api/health every 10 minutes.\n";
        std::thread([renderUrl] {
            while (true) {
                std::this_thread::sleep_for(std::chrono::minutes(10));
                std::string ignored;
                curlRequest(renderUrl + "/api/health", {}, "", ignored);
            }
        }).detach();
    }

    server.run([&api](const HttpRequest& request) { return api.handle(request); });
    return 0;
}
