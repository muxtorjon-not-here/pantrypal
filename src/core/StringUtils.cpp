// StringUtils.cpp - implementation of the text and date helpers.
#include "StringUtils.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>

std::string toLower(const std::string& text) {
    std::string result = text;
    for (char& c : result) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

std::string trim(const std::string& text) {
    const std::string spaces = " \t\r\n";
    size_t start = text.find_first_not_of(spaces);
    if (start == std::string::npos) return "";
    size_t end = text.find_last_not_of(spaces);
    return text.substr(start, end - start + 1);
}

bool startsWith(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool containsText(const std::string& haystack, const std::string& needle) {
    return toLower(haystack).find(toLower(needle)) != std::string::npos;
}

std::vector<std::string> split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string current;
    std::stringstream stream(text);
    while (std::getline(stream, current, separator)) {
        current = trim(current);
        if (!current.empty()) parts.push_back(current);
    }
    return parts;
}

std::string join(const std::vector<std::string>& parts, const std::string& glue) {
    std::string result;
    for (size_t i = 0; i < parts.size(); i++) {
        if (i > 0) result += glue;
        result += parts[i];
    }
    return result;
}

// Uzbek phone keyboards type o' and g' with "curly" apostrophes (U+02BB, U+02BC, U+2018, U+2019) or a backtick.
// Returns how many bytes of 'text' at 'i' are such an apostrophe (0 = none).
static size_t apostropheLength(const std::string& text, size_t i) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == '`') return 1;
    if (c == 0xCA && i + 1 < text.size()) {
        unsigned char d = static_cast<unsigned char>(text[i + 1]);
        if (d == 0xBB || d == 0xBC) return 2;
    }
    if (c == 0xE2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80) {
        unsigned char d = static_cast<unsigned char>(text[i + 2]);
        if (d == 0x98 || d == 0x99) return 3;
    }
    return 0;
}

// Lowercase for Russian letters (UTF-8 uses two bytes each): "А".."П" -> "а".."п", "Р".."Я" -> "р".."я", "Ё" -> "ё".
// Returns true and changes the two bytes at 'i' when it was a capital Cyrillic letter.
static bool lowerCyrillic(std::string& out, const std::string& text, size_t i) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if (c != 0xD0 || i + 1 >= text.size()) return false;
    unsigned char d = static_cast<unsigned char>(text[i + 1]);
    if (d >= 0x90 && d <= 0x9F) out += {static_cast<char>(0xD0), static_cast<char>(d + 0x20)};
    else if (d >= 0xA0 && d <= 0xAF) out += {static_cast<char>(0xD1), static_cast<char>(d - 0x20)};
    else if (d == 0x81) out += {static_cast<char>(0xD1), static_cast<char>(0x91)};
    else return false;
    return true;
}

std::string normalizeName(const std::string& text) {
    std::string result;
    bool lastWasSpace = true; // true so leading spaces are skipped
    for (size_t i = 0; i < text.size(); i++) {
        if (size_t length = apostropheLength(text, i)) {
            result += '\'';
            lastWasSpace = false;
            i += length - 1;
            continue;
        }
        if (lowerCyrillic(result, text, i)) {
            lastWasSpace = false;
            i++;
            continue;
        }
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (std::isalnum(c) || c == '\'' || c == '-' || c >= 128) {
            result += static_cast<char>(std::tolower(c));
            lastWasSpace = false;
        } else if (!lastWasSpace) {
            // any space or punctuation becomes one single space
            result += ' ';
            lastWasSpace = true;
        }
    }
    if (!result.empty() && result.back() == ' ') result.pop_back();
    return result;
}

std::string singularize(const std::string& word) {
    size_t n = word.size();
    if (n > 4 && word.compare(n - 3, 3, "ies") == 0) return word.substr(0, n - 3) + "y"; // berries
    if (n > 4 && word.compare(n - 3, 3, "oes") == 0) return word.substr(0, n - 2);       // tomatoes
    if (n > 4 && (word.compare(n - 4, 4, "ches") == 0 || word.compare(n - 4, 4, "shes") == 0))
        return word.substr(0, n - 2);                                                     // peaches
    if (n > 3 && word[n - 1] == 's' && word[n - 2] != 's') return word.substr(0, n - 1);  // eggs
    return word;
}

int levenshtein(const std::string& a, const std::string& b) {
    // Classic dynamic programming table, but we only keep two rows to save memory.
    std::vector<int> previous(b.size() + 1), current(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) previous[j] = static_cast<int>(j);

    for (size_t i = 1; i <= a.size(); i++) {
        current[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); j++) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            current[j] = std::min({previous[j] + 1,          // delete
                                   current[j - 1] + 1,       // insert
                                   previous[j - 1] + cost}); // replace
        }
        previous.swap(current);
    }
    return previous[b.size()];
}

std::string formatThousands(long long value) {
    bool negative = value < 0;
    std::string digits = std::to_string(negative ? -value : value);
    std::string result;
    int count = 0;
    for (int i = static_cast<int>(digits.size()) - 1; i >= 0; i--) {
        result.insert(result.begin(), digits[i]);
        if (++count % 3 == 0 && i > 0) result.insert(result.begin(), ',');
    }
    return negative ? "-" + result : result;
}

bool parseInt(const std::string& text, int& result) {
    std::string t = trim(text);
    if (t.empty() || t.size() > 9) return false;
    size_t start = (t[0] == '-' || t[0] == '+') ? 1 : 0;
    if (start == t.size()) return false;
    for (size_t i = start; i < t.size(); i++) {
        if (!std::isdigit(static_cast<unsigned char>(t[i]))) return false;
    }
    result = std::stoi(t);
    return true;
}

// ---------------- dates ----------------

static bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

bool isValidDate(const std::string& date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9}) {
        if (!std::isdigit(static_cast<unsigned char>(date[i]))) return false;
    }
    int year = std::stoi(date.substr(0, 4));
    int month = std::stoi(date.substr(5, 2));
    int day = std::stoi(date.substr(8, 2));
    if (year < 2000 || year > 2100 || month < 1 || month > 12 || day < 1) return false;
    const int daysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = daysInMonth[month - 1];
    if (month == 2 && isLeapYear(year)) maxDay = 29;
    return day <= maxDay;
}

static std::tm dateToTm(const std::string& date) {
    std::tm t = {};
    t.tm_year = std::stoi(date.substr(0, 4)) - 1900;
    t.tm_mon = std::stoi(date.substr(5, 2)) - 1;
    t.tm_mday = std::stoi(date.substr(8, 2));
    t.tm_hour = 12; // noon avoids daylight-saving surprises
    return t;
}

static std::string tmToDate(const std::tm& t) {
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &t);
    return buffer;
}

std::string todayDate() {
    std::time_t now = std::time(nullptr);
    std::tm local = *std::localtime(&now);
    return tmToDate(local);
}

int daysBetween(const std::string& from, const std::string& to) {
    std::tm a = dateToTm(from);
    std::tm b = dateToTm(to);
    std::time_t ta = std::mktime(&a);
    std::time_t tb = std::mktime(&b);
    double seconds = std::difftime(tb, ta);
    // round to the nearest whole day
    return static_cast<int>(seconds >= 0 ? (seconds + 43200) / 86400 : (seconds - 43200) / 86400);
}

std::string addDays(const std::string& date, int days) {
    std::tm t = dateToTm(date);
    t.tm_mday += days;
    std::mktime(&t); // normalises e.g. 32 January into 1 February
    return tmToDate(t);
}
