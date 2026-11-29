// Http.cpp - minimal HTTP server: parse requests, build responses, sockets and static files.
#include "Http.h"
#include "../core/StringUtils.h"

#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
static const socket_t BAD_SOCKET = INVALID_SOCKET;
static void closeSocket(socket_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netdb.h> // getaddrinfo (used to list this computer's addresses)
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int socket_t;
static const socket_t BAD_SOCKET = -1;
static void closeSocket(socket_t s) { close(s); }
#endif


std::string HttpRequest::param(const std::string& name, const std::string& fallback) const {
    auto f = form.find(name);
    if (f != form.end()) return f->second;
    auto q = query.find(name);
    if (q != query.end()) return q->second;
    return fallback;
}

static int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(const std::string& text) {
    std::string result;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '+') {
            result += ' ';
        } else if (text[i] == '%' && i + 2 < text.size() && hexValue(text[i + 1]) >= 0 && hexValue(text[i + 2]) >= 0) {
            result += static_cast<char>(hexValue(text[i + 1]) * 16 + hexValue(text[i + 2]));
            i += 2;
        } else {
            result += text[i];
        }
    }
    return result;
}

std::map<std::string, std::string> parseUrlEncoded(const std::string& text) {
    std::map<std::string, std::string> values;
    std::stringstream stream(text);
    std::string pair;
    while (std::getline(stream, pair, '&')) {
        if (pair.empty()) continue;
        size_t equals = pair.find('=');
        if (equals == std::string::npos) values[urlDecode(pair)] = "";
        else values[urlDecode(pair.substr(0, equals))] = urlDecode(pair.substr(equals + 1));
    }
    return values;
}

bool parseHttpRequest(const std::string& raw, HttpRequest& request) {
    size_t headEnd = raw.find("\r\n\r\n");
    if (headEnd == std::string::npos) return false;

    std::stringstream head(raw.substr(0, headEnd));
    std::string requestLine;
    if (!std::getline(head, requestLine)) return false;
    requestLine = trim(requestLine);

    std::stringstream lineStream(requestLine);
    std::string target, version;
    lineStream >> request.method >> target >> version;
    if (request.method.empty() || target.empty() || target[0] != '/' || !startsWith(version, "HTTP/")) return false;

    size_t questionMark = target.find('?');
    request.path = urlDecode(target.substr(0, questionMark));
    if (questionMark != std::string::npos) request.query = parseUrlEncoded(target.substr(questionMark + 1));

    std::string headerLine;
    while (std::getline(head, headerLine)) {
        size_t colon = headerLine.find(':');
        if (colon == std::string::npos) continue;
        request.headers[toLower(trim(headerLine.substr(0, colon)))] = trim(headerLine.substr(colon + 1));
    }

    request.body = raw.substr(headEnd + 4);
    auto type = request.headers.find("content-type");
    if (type != request.headers.end() && startsWith(toLower(type->second), "application/x-www-form-urlencoded")) {
        request.form = parseUrlEncoded(request.body);
    }
    return true;
}

std::string statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 206: return "Partial Content";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 409: return "Conflict";
        case 429: return "Too Many Requests";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 416: return "Range Not Satisfiable";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Unknown";
    }
}

std::string buildResponse(const HttpResponse& response) {
    std::string out = "HTTP/1.1 " + std::to_string(response.status) + " " + statusText(response.status) + "\r\n";
    out += "Content-Type: " + response.contentType + "\r\n";
    out += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
    out += "Connection: close\r\n";
    out += "X-Content-Type-Options: nosniff\r\n";
    out += "X-Frame-Options: DENY\r\n"; // other sites may not show our pages inside a frame
    out += "Referrer-Policy: same-origin\r\n";
    for (const auto& header : response.headers) out += header.first + ": " + header.second + "\r\n";
    out += "\r\n";
    if (!response.headOnly) out += response.body;
    return out;
}

std::string mimeTypeFor(const std::string& path) {
    std::string lower = toLower(path);
    auto endsWith = [&](const std::string& ext) {
        return lower.size() >= ext.size() && lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0;
    };
    if (endsWith(".html")) return "text/html; charset=utf-8";
    if (endsWith(".css")) return "text/css; charset=utf-8";
    if (endsWith(".js")) return "application/javascript; charset=utf-8";
    if (endsWith(".json")) return "application/json; charset=utf-8";
    if (endsWith(".png")) return "image/png";
    if (endsWith(".mp4")) return "video/mp4";
    if (endsWith(".webm")) return "video/webm";
    // Chrome and Firefox play most .mkv files when they are announced as WebM (both are Matroska).
    if (endsWith(".mkv")) return "video/webm";
    if (endsWith(".mov")) return "video/quicktime";
    if (endsWith(".wmv")) return "video/x-ms-wmv";
    if (endsWith(".jpg") || endsWith(".jpeg")) return "image/jpeg";
    if (endsWith(".svg")) return "image/svg+xml";
    if (endsWith(".ico")) return "image/x-icon";
    if (endsWith(".webmanifest")) return "application/manifest+json";
    return "application/octet-stream";
}

std::string cookieValue(const std::string& cookieHeader, const std::string& name) {
    for (const std::string& part : split(cookieHeader, ';')) {
        size_t equals = part.find('=');
        if (equals != std::string::npos && trim(part.substr(0, equals)) == name) return trim(part.substr(equals + 1));
    }
    return "";
}

HttpResponse serveStaticFile(const std::string& rootDir, const std::string& urlPath, const std::string& rangeHeader,
                             const std::string& ifNoneMatch) {
    HttpResponse response;
    std::string relative = urlPath == "/" ? "/index.html" : urlPath;
    // Never allow leaving the web folder.
    if (relative.find("..") != std::string::npos || relative.find('\\') != std::string::npos) {
        response.status = 403;
        response.body = "Forbidden";
        return response;
    }
    std::string fullPath = rootDir + relative;
    std::ifstream file(fullPath, std::ios::binary);
    std::error_code ec;
    if (!file.is_open() || std::filesystem::is_directory(fullPath, ec)) {
        response.status = 404;
        response.body = "Not found: " + urlPath;
        return response;
    }
    long long size = static_cast<long long>(std::filesystem::file_size(fullPath, ec));
    if (ec) size = 0;
    // ETag = a short "fingerprint" of the file version (size + change time). The browser sends it back;
    // if the file did not change we answer "304 Not Modified" without sending the file again.
    auto changed = std::filesystem::last_write_time(fullPath, ec);
    std::string etag = "\"" + std::to_string(size) + "-" +
                       std::to_string(ec ? 0 : static_cast<long long>(changed.time_since_epoch().count() % 1000000000000LL)) + "\"";
    response.contentType = mimeTypeFor(relative);
    // Photos and videos never change, so the browser may keep them; pages and scripts are re-checked (cheap with the ETag).
    response.headers["Cache-Control"] = startsWith(relative, "/media/") ? "max-age=86400" : "no-cache";
    response.headers["Accept-Ranges"] = "bytes";
    response.headers["ETag"] = etag;
    if (!ifNoneMatch.empty() && trim(ifNoneMatch) == etag) {
        response.status = 304;
        return response;
    }
    // Reads 'count' bytes starting at 'start' straight from the disk (not the whole file).
    auto readPart = [&file](long long start, long long count) {
        std::string part(static_cast<size_t>(count), '\0');
        file.seekg(start);
        file.read(&part[0], count);
        part.resize(static_cast<size_t>(file.gcount()));
        return part;
    };

    // Video players ask for parts of the file: "Range: bytes=1000-" or "bytes=1000-1999".
    std::string range = toLower(trim(rangeHeader));
    if (startsWith(range, "bytes=") && range.find(',') == std::string::npos) {
        size_t dash = range.find('-');
        int first = 0, last = 0;
        std::string a = range.substr(6, dash == std::string::npos ? std::string::npos : dash - 6);
        std::string b = dash == std::string::npos ? "" : range.substr(dash + 1);
        long long start = 0, end = size - 1;
        bool ok = dash != std::string::npos;
        if (ok && !a.empty() && parseInt(a, first)) start = first;
        else if (ok && a.empty() && parseInt(b, last)) start = size - last; // "bytes=-500" = last 500 bytes
        else ok = false;
        bool openEnded = b.empty();
        if (ok && !a.empty() && !b.empty()) ok = parseInt(b, last), end = last;
        if (end >= size) end = size - 1;
        // "bytes=1000-" (the rest of the file): send one piece; the player asks for the next one itself.
        if (openEnded && end - start + 1 > MAX_RANGE_BYTES) end = start + MAX_RANGE_BYTES - 1;
        if (!ok || start < 0 || start > end) {
            response.status = 416;
            response.body = "";
            response.headers["Content-Range"] = "bytes */" + std::to_string(size);
            return response;
        }
        response.status = 206;
        response.body = readPart(start, end - start + 1);
        response.headers["Content-Range"] = "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" + std::to_string(size);
        return response;
    }
    response.body = readPart(0, size);
    return response;
}

// ---------------- sockets ----------------

std::vector<std::string> localIpAddresses() {
    std::vector<std::string> result;
    char name[256];
    if (gethostname(name, sizeof(name)) != 0) return result;
    addrinfo hints{};
    hints.ai_family = AF_INET; // IPv4 is what people type into a browser
    addrinfo* list = nullptr;
    if (getaddrinfo(name, nullptr, &hints, &list) != 0) return result;
    for (addrinfo* a = list; a != nullptr; a = a->ai_next) {
        char text[INET_ADDRSTRLEN];
        const sockaddr_in* ip = reinterpret_cast<const sockaddr_in*>(a->ai_addr);
        if (inet_ntop(AF_INET, &ip->sin_addr, text, sizeof(text)) == nullptr) continue;
        std::string address = text;
        bool duplicate = false;
        for (const std::string& seen : result) duplicate = duplicate || seen == address;
        if (!duplicate && address.rfind("127.", 0) != 0) result.push_back(address);
    }
    freeaddrinfo(list);
    return result;
}

bool HttpServer::start(const std::string& host, int port, std::string& error) {
#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        error = "WSAStartup failed";
        return false;
    }
#endif
    socket_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BAD_SOCKET) {
        error = "Could not create socket";
        return false;
    }
#ifndef _WIN32
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
#endif
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    address.sin_addr.s_addr = inet_addr(host.c_str());

    if (bind(s, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        error = "Port " + std::to_string(port) + " is already in use or not allowed";
        closeSocket(s);
        return false;
    }
    if (listen(s, 64) != 0) {
        error = "listen() failed";
        closeSocket(s);
        return false;
    }
    listenSocket_ = static_cast<long long>(s);
    return true;
}

// Reads one full request (head + body) from a client socket.
static bool readRequest(socket_t client, std::string& raw, bool& tooLarge) {
    std::vector<char> buffer(65536);
    size_t expectedTotal = 0;
    tooLarge = false;
    while (true) {
        int received = recv(client, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (received <= 0) return false;
        raw.append(buffer.data(), static_cast<size_t>(received));
        if (raw.size() > MAX_REQUEST_BYTES + 65536) {
            tooLarge = true;
            return false;
        }
        // Search for the end of the headers only until we found it once; a big upload would
        // otherwise be searched again after every piece that arrives.
        if (expectedTotal == 0) {
            size_t headEnd = raw.find("\r\n\r\n");
            if (headEnd == std::string::npos) {
                if (raw.size() > 65536) return false; // no real browser sends headers this big
                continue;
            }
            size_t contentLength = 0;
            std::string head = toLower(raw.substr(0, headEnd));
            size_t pos = head.find("content-length:");
            if (pos != std::string::npos) {
                int length = 0;
                size_t lineEnd = head.find("\r\n", pos);
                if (parseInt(head.substr(pos + 15, lineEnd - pos - 15), length) && length >= 0)
                    contentLength = static_cast<size_t>(length);
            }
            // Only uploads may be big; the path is the second word of the first line ("POST /api/... HTTP/1.1").
            size_t pathStart = raw.find(' ');
            bool upload = pathStart != std::string::npos && raw.compare(pathStart + 1, UPLOAD_PATH.size(), UPLOAD_PATH) == 0;
            if (contentLength > (upload ? MAX_REQUEST_BYTES : MAX_NORMAL_REQUEST_BYTES)) {
                tooLarge = true;
                return false;
            }
            expectedTotal = headEnd + 4 + contentLength;
        }
        if (raw.size() >= expectedTotal) return true;
    }
}

static void sendAll(socket_t client, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        int n = send(client, data.data() + sent, static_cast<int>(data.size() - sent), 0);
        if (n <= 0) return;
        sent += static_cast<size_t>(n);
    }
}

static std::atomic<int> openConnections{0};

// The address of the computer on the other end of the socket (for the login lock).
static std::string peerAddress(socket_t client) {
    sockaddr_in address{};
#ifdef _WIN32
    int length = sizeof(address);
#else
    socklen_t length = sizeof(address);
#endif
    if (getpeername(client, reinterpret_cast<sockaddr*>(&address), &length) != 0) return "";
    char text[INET_ADDRSTRLEN] = {0};
    return inet_ntop(AF_INET, &address.sin_addr, text, sizeof(text)) ? std::string(text) : "";
}

static void handleClient(socket_t client, RequestHandler handler) {
    // Do not wait forever for slow or idle clients (browsers sometimes open spare connections).
#ifdef _WIN32
    DWORD timeout = 5000;
#else
    timeval timeout{5, 0};
#endif
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

    std::string raw;
    bool tooLarge = false;
    HttpResponse response;
    if (readRequest(client, raw, tooLarge)) {
        HttpRequest request;
        if (parseHttpRequest(raw, request)) {
            request.remoteAddress = peerAddress(client);
            try {
                response = handler(request);
            } catch (const std::exception& ex) {
                // The details are for us (server log), not for visitors.
                std::cerr << "  error while answering " << request.method << " " << request.path << ": " << ex.what() << "\n";
                response = HttpResponse();
                response.status = 500;
                response.body = "Server error. Please try again.";
            }
        } else {
            response.status = 400;
            response.body = "Bad request";
        }
        sendAll(client, buildResponse(response));
    } else if (tooLarge) {
        response.status = 413;
        response.body = "Request too large";
        sendAll(client, buildResponse(response));
    }
    closeSocket(client);
    openConnections--;
}

void HttpServer::run(const RequestHandler& handler) {
    socket_t server = static_cast<socket_t>(listenSocket_);
    while (true) {
        socket_t client = accept(server, nullptr, nullptr);
        if (client == BAD_SOCKET) continue;
        if (openConnections >= MAX_OPEN_CONNECTIONS) {
            // Too busy: answer at once instead of starting yet another thread.
            HttpResponse busy;
            busy.status = 503;
            busy.body = "The server is busy. Please try again in a moment.";
            busy.headers["Retry-After"] = "2";
            sendAll(client, buildResponse(busy));
            closeSocket(client);
            continue;
        }
        openConnections++;
        std::thread(handleClient, client, handler).detach();
    }
}
