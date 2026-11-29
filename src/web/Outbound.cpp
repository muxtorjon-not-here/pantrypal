// Outbound.cpp - talking to other websites with curl (see Outbound.h).
#include "Outbound.h"
#include "../core/Security.h"
#include "../core/StringUtils.h"
#include "Json.h"

#include <cctype>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

namespace fs = std::filesystem;

static std::string readWholeFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

int curlRequest(const std::string& url, const std::vector<std::string>& headers, const std::string& body,
                std::string& response) {
    response.clear();
    // Unique temporary file names, so two requests at the same time do not mix their files.
    std::string base = (fs::temp_directory_path() / ("pantrypal-" + randomHex(8))).string();
    std::string headerFile = base + ".headers", bodyFile = base + ".body", outFile = base + ".out";
    {
        std::ofstream h(headerFile, std::ios::binary);
        for (const std::string& line : headers) h << line << "\n";
    }
    std::string command = "curl -sS --max-time 20 -o \"" + outFile + "\" -w \"%{http_code}\" -H @\"" + headerFile + "\"";
    if (!body.empty()) {
        std::ofstream(bodyFile, std::ios::binary) << body;
        command += " --data-binary @\"" + bodyFile + "\"";
    }
    command += " \"" + url + "\"";

    // popen runs the command and lets us read what it prints: curl prints only the HTTP status code (-w).
    std::string printed;
    if (FILE* pipe = popen(command.c_str(), "r")) {
        char buffer[64];
        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) printed += buffer;
        pclose(pipe);
    }
    response = readWholeFile(outFile);
    std::error_code ignored;
    for (const std::string& file : {headerFile, bodyFile, outFile}) fs::remove(file, ignored);
    int status = 0;
    if (!parseInt(trim(printed), status)) status = 0;
    return status;
}

bool convertVideoToMp4(const std::string& input, const std::string& output) {
    // Both paths are built by the server (recipe id + step number), never typed by the user, so quoting is enough.
    // -an is not used: clips are played muted, but keeping the sound costs little.
    // +faststart puts the index at the front, so the browser can start playing before the whole file arrived.
    std::string command = "ffmpeg -y -loglevel error -i \"" + input +
                          "\" -c:v libx264 -preset veryfast -crf 26 -pix_fmt yuv420p -c:a aac -movflags +faststart \"" +
                          output + "\"";
#ifdef _WIN32
    command += " >NUL 2>&1";
#else
    command += " >/dev/null 2>&1";
#endif
    std::error_code ec;
    bool ok = std::system(command.c_str()) == 0 && fs::file_size(output, ec) > 0 && !ec;
    if (!ok) fs::remove(output, ec);
    return ok;
}

// Appends one UTF-8 character for a \uXXXX escape (enough for names like "Алишер").
static void appendUtf8(std::string& out, unsigned code) {
    if (code < 0x80) out += static_cast<char>(code);
    else if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

std::string jsonField(const std::string& json, const std::string& key) {
    size_t pos = json.find("\"" + key + "\"");
    if (pos == std::string::npos) return "";
    pos += key.size() + 2;
    while (pos < json.size() && (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ':')) pos++;
    if (pos >= json.size()) return "";
    std::string value;
    if (json[pos] != '"') { // number, true, false
        while (pos < json.size() && json[pos] != ',' && json[pos] != '}' && json[pos] != '\n') value += json[pos++];
        return trim(value);
    }
    for (pos++; pos < json.size() && json[pos] != '"'; pos++) {
        if (json[pos] != '\\' || pos + 1 >= json.size()) {
            value += json[pos];
            continue;
        }
        char e = json[++pos];
        if (e == 'n') value += '\n';
        else if (e == 't') value += '\t';
        else if (e == 'u' && pos + 4 < json.size()) {
            unsigned code = 0;
            for (int i = 1; i <= 4; i++) {
                char h = static_cast<char>(std::tolower(static_cast<unsigned char>(json[pos + i])));
                code = code * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h)) ? h - '0' : h - 'a' + 10);
            }
            appendUtf8(value, code);
            pos += 4;
        } else value += e; // \" \\ \/
    }
    return value;
}

// ---------------- Google sign-in ----------------

bool looksLikeGoogleToken(const std::string& token) {
    if (token.size() < 20 || token.size() > 4096) return false;
    for (char c : token) {
        bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

std::string checkGoogleAnswer(const std::string& json, const std::string& clientId, long long now, GoogleIdentity& who) {
    // The ticket must be made for our website, by Google, not expired, with an email Google has verified.
    if (jsonField(json, "aud") != clientId) return "This Google sign-in was not made for PantryPal.";
    std::string issuer = jsonField(json, "iss");
    if (issuer != "accounts.google.com" && issuer != "https://accounts.google.com") return "Google sign-in failed.";
    long long expires = 0;
    try {
        expires = std::stoll(jsonField(json, "exp"));
    } catch (...) {
        return "Google sign-in failed.";
    }
    if (expires <= now) return "Google sign-in expired, please try again.";
    if (jsonField(json, "email_verified") != "true") return "Your Google email address is not verified.";
    who.googleId = jsonField(json, "sub");
    who.email = toLower(jsonField(json, "email"));
    who.name = jsonField(json, "name");
    who.nonce = jsonField(json, "nonce");
    if (who.googleId.empty() || who.email.empty()) return "Google sign-in failed.";
    return "";
}

std::string verifyGoogleToken(const std::string& idToken, const std::string& clientId, GoogleIdentity& who) {
    if (clientId.empty()) return "Google sign-in is not set up on this server.";
    if (!looksLikeGoogleToken(idToken)) return "Google sign-in failed.";
    std::string answer;
    int status = curlRequest("https://oauth2.googleapis.com/tokeninfo?id_token=" + idToken, {}, "", answer);
    if (status == 0) return "Could not reach Google. Please try again.";
    if (status != 200) return "Google did not accept this sign-in. Please try again.";
    return checkGoogleAnswer(answer, clientId, static_cast<long long>(std::time(nullptr)), who);
}

// ---------------- email ----------------

std::string emailHtml(const std::string& text) {
    std::string html = "<div style=\"font-family:Arial,sans-serif;font-size:15px;line-height:1.5;color:#222\">";
    for (size_t i = 0; i < text.size(); i++) {
        // Links become clickable: from "http" up to the next space or line break.
        if (text.compare(i, 8, "https://") == 0 || text.compare(i, 7, "http://") == 0) {
            size_t end = i;
            while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end])) && text[end] != '<' &&
                   text[end] != '"')
                end++;
            std::string url = text.substr(i, end - i);
            html += "<a href=\"" + url + "\">" + url + "</a>";
            i = end - 1;
            continue;
        }
        char c = text[i];
        if (c == '&') html += "&amp;";
        else if (c == '<') html += "&lt;";
        else if (c == '>') html += "&gt;";
        else if (c == '"') html += "&quot;";
        else if (c == '\n') html += "<br>";
        else if (c != '\r') html += c;
    }
    return html + "</div>";
}

void Mailer::configure(const std::string& apiKey, const std::string& fromEmail, const std::string& fromName,
                       const std::string& outboxFile) {
    apiKey_ = apiKey;
    fromEmail_ = fromEmail;
    fromName_ = fromName.empty() ? "PantryPal" : fromName;
    outboxFile_ = outboxFile;
}

std::string Mailer::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!configured())
        return "Email is not set up (BREVO_API_KEY and MAIL_FROM are empty): emails are only written to outbox.txt.";
    std::string text = "Email works through Brevo from " + fromEmail_ + ". Sent: " + std::to_string(sent_) +
                       ", failed: " + std::to_string(failed_) + ", waiting: " + std::to_string(queue_.size()) + ".";
    if (!lastError_.empty()) text += " Last error: " + lastError_;
    return text;
}

size_t Mailer::waiting() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

void Mailer::send(const Email& email) {
    if (!configured()) {
        // Development mode: keep the email on this computer so the links can still be clicked.
        std::ofstream file(outboxFile_, std::ios::app);
        file << "To: " << email.to << "\nSubject: " << email.subject << "\n\n" << email.text << "\n-----\n";
        std::cout << "  [email not sent, no BREVO_API_KEY] to " << email.to << ": " << email.subject << "\n";
        sent_++;
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(email);
    if (!threadStarted_) {
        threadStarted_ = true;
        std::thread([this] { worker(); }).detach();
    }
    wake_.notify_one();
}

void Mailer::worker() {
    while (true) {
        Email next;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) return;
            next = queue_.front();
            queue_.pop_front();
        }
        std::string error;
        if (deliver(next, error)) {
            sent_++;
        } else {
            failed_++;
            std::lock_guard<std::mutex> lock(mutex_);
            lastError_ = error;
            std::cout << "  warning: email to " << next.to << " failed: " << error << "\n";
        }
        // Brevo's free plan is happiest with a short pause between emails.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

bool Mailer::deliver(const Email& email, std::string& error) {
    JsonWriter j;
    j.beginObject();
    j.key("sender").beginObject().key("name").value(fromName_).key("email").value(fromEmail_).endObject();
    j.key("to").beginArray().beginObject().key("email").value(email.to).endObject().endArray();
    j.key("subject").value(email.subject);
    j.key("textContent").value(email.text);
    j.key("htmlContent").value(emailHtml(email.text));
    j.endObject();
    std::string answer;
    int status = curlRequest("https://api.brevo.com/v3/smtp/email",
                             {"accept: application/json", "content-type: application/json", "api-key: " + apiKey_},
                             j.str(), answer);
    if (status >= 200 && status < 300) return true;
    error = status == 0 ? "could not reach Brevo" : "Brevo answered " + std::to_string(status) + " " + jsonField(answer, "message");
    return false;
}

Mailer::~Mailer() {
    std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
    wake_.notify_all();
}
