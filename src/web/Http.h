// Http.h
// A tiny HTTP/1.1 server written from scratch with sockets, so the whole website is served by our C++ program.
// Works on Windows (Winsock) and Linux/macOS (POSIX sockets).
#ifndef PANTRYPAL_HTTP_H
#define PANTRYPAL_HTTP_H

#include <functional>
#include <map>
#include <string>
#include <vector>

struct HttpRequest {
    std::string method;                         // GET, POST
    std::string path;                           // "/api/recipes" (without the ?query part)
    std::map<std::string, std::string> query;   // ?a=1&b=2
    std::map<std::string, std::string> headers; // header names are lowercase
    std::map<std::string, std::string> form;    // POST body (application/x-www-form-urlencoded)
    std::string body;
    std::string remoteAddress;                  // the visitor's IP address as our socket sees it

    // Returns the value from the form or query string, or 'fallback'.
    std::string param(const std::string& name, const std::string& fallback = "") const;
};

struct HttpResponse {
    int status = 200;
    std::string contentType = "text/plain; charset=utf-8";
    std::string body;
    std::map<std::string, std::string> headers;
    bool headOnly = false; // answer to a HEAD request: send the headers (with the real length) but no body
};

// ---- pure helper functions (unit tested) ----
std::string urlDecode(const std::string& text);
std::map<std::string, std::string> parseUrlEncoded(const std::string& text);
// Parses the head (request line + headers) and the body. Returns false for malformed requests.
bool parseHttpRequest(const std::string& raw, HttpRequest& request);
std::string statusText(int status);
std::string buildResponse(const HttpResponse& response);
std::string mimeTypeFor(const std::string& path);
// Reads one cookie from a "Cookie: a=1; b=2" header. Returns "" if it is not there.
std::string cookieValue(const std::string& cookieHeader, const std::string& name);

// The biggest request we accept (step videos are uploaded in one request) - only for uploads.
const size_t MAX_REQUEST_BYTES = 40 * 1024 * 1024;
// Every other request is small (forms, recipe text); a smaller limit stops anyone filling our memory.
const size_t MAX_NORMAL_REQUEST_BYTES = 1024 * 1024;
// Only this path may send MAX_REQUEST_BYTES.
const std::string UPLOAD_PATH = "/api/admin/upload";
// At most this many visitors are served at the same time (each one gets a thread); more get "503, try again".
const int MAX_OPEN_CONNECTIONS = 64;
// A video player asking for "the rest of the file" gets at most this much per answer and then asks again,
// so a 10 MB clip never sits in memory all at once.
const long long MAX_RANGE_BYTES = 2 * 1024 * 1024;

using RequestHandler = std::function<HttpResponse(const HttpRequest&)>;

class HttpServer {
public:
    // Opens the listening socket. Returns false (with a message) if the port is busy.
    bool start(const std::string& host, int port, std::string& error);
    // Accepts connections forever; every connection is handled on its own thread.
    void run(const RequestHandler& handler);

private:
    long long listenSocket_ = -1; // stored as a number so this header needs no OS headers
};

// Serves a file from 'rootDir' (e.g. web/index.html). Blocks "../" tricks.
// Returns this computer's IPv4 addresses (without 127.x), so the server can tell teammates on the
// same Wi-Fi exactly which address to open. Call after HttpServer::start (sockets must be set up).
std::vector<std::string> localIpAddresses();

// 'rangeHeader' is the browser's "Range: bytes=start-end" header (used by video players), or "".
// 'ifNoneMatch' is the browser's "If-None-Match" header: if the file did not change we answer 304 (no body).
HttpResponse serveStaticFile(const std::string& rootDir, const std::string& urlPath, const std::string& rangeHeader = "",
                             const std::string& ifNoneMatch = "");

#endif
