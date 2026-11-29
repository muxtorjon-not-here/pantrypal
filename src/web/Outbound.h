// Outbound.h
// Everything where our server talks to OTHER websites over https:
//   - sending emails through Brevo's email API (verification links, newsletters),
//   - checking a "Sign in with Google" ticket with Google,
//   - pinging our own address so the free Render server does not fall asleep.
// Writing TLS (https encryption) from scratch is far beyond this course, so we run the standard
// 'curl' program (built into Windows 10+ and installed in our Docker image), like DataSync runs 'git'.
// Nothing typed by a user is ever put into the command line: request bodies and headers go through
// temporary files, and the only user value in a URL (the Google ticket) is checked character by character.
#ifndef PANTRYPAL_OUTBOUND_H
#define PANTRYPAL_OUTBOUND_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

// Runs curl. 'body' empty = GET request. Returns the HTTP status (0 if curl itself failed) and fills 'response'.
int curlRequest(const std::string& url, const std::vector<std::string>& headers, const std::string& body,
                std::string& response);

// Runs ffmpeg to turn a video (MKV, MOV, WMV...) into an MP4 (H.264 + AAC) that every browser can play.
// Returns false when ffmpeg is not installed or the conversion failed (then 'output' does not exist).
bool convertVideoToMp4(const std::string& input, const std::string& output);

// Reads "key": "value" (or "key": 123 / true) from a flat JSON object. Returns "" if missing.
// Enough for the short answers of Google and Brevo; it is not a full JSON parser.
std::string jsonField(const std::string& json, const std::string& key);

// ---------------- Google sign-in ----------------
struct GoogleIdentity {
    std::string googleId; // "sub": Google's permanent id for this person
    std::string email;
    std::string name;
    std::string nonce;    // the random value we put into the sign-in request (redirect sign-in only)
};
// True if 'token' only has the characters a Google ID token (a JWT) can have.
bool looksLikeGoogleToken(const std::string& token);
// Asks Google whether the ID token from the "Sign in with Google" button is real, unexpired, verified
// and made for OUR site ('clientId'). Returns "" and fills 'who' on success, otherwise the problem.
std::string verifyGoogleToken(const std::string& idToken, const std::string& clientId, GoogleIdentity& who);
// The checks on Google's answer, kept apart so they can be unit tested without the internet.
std::string checkGoogleAnswer(const std::string& json, const std::string& clientId, long long now, GoogleIdentity& who);

// ---------------- email ----------------
struct Email {
    std::string to;
    std::string subject;
    std::string text; // plain text; the HTML version is made from it
};

// Sends emails one by one on a background thread, so a newsletter to 200 users does not make the website wait.
// Without an API key (e.g. on a laptop) nothing leaves the computer: emails are appended to 'outboxFile'
// and printed in the server window, so verification links can still be tested.
class Mailer {
public:
    void configure(const std::string& apiKey, const std::string& fromEmail, const std::string& fromName,
                   const std::string& outboxFile);
    bool configured() const { return !apiKey_.empty() && !fromEmail_.empty(); }
    void send(const Email& email);
    std::string status() const; // one line for the owner's admin page
    int sentCount() const { return sent_; }
    int failedCount() const { return failed_; }
    size_t waiting() const;
    ~Mailer();

private:
    std::string apiKey_, fromEmail_, fromName_, outboxFile_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Email> queue_;
    bool threadStarted_ = false;
    bool stopping_ = false;
    std::atomic<int> sent_{0};
    std::atomic<int> failed_{0};
    std::string lastError_;
    void worker();
    bool deliver(const Email& email, std::string& error);
};

// Turns plain text into simple HTML (escaped, line breaks kept) for the email body.
std::string emailHtml(const std::string& text);

#endif
