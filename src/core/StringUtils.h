// StringUtils.h
// Small helper functions for working with text and dates.
// Used by every other part of PantryPal (console app, web server and tests).
#ifndef PANTRYPAL_STRING_UTILS_H
#define PANTRYPAL_STRING_UTILS_H

#include <string>
#include <vector>

// ---------- basic text helpers ----------
std::string toLower(const std::string& text);
std::string trim(const std::string& text);
bool startsWith(const std::string& text, const std::string& prefix);
bool containsText(const std::string& haystack, const std::string& needle); // case-insensitive

// Split "a, b ,c" by ',' into {"a","b","c"} (parts are trimmed, empty parts skipped).
std::vector<std::string> split(const std::string& text, char separator);
std::string join(const std::vector<std::string>& parts, const std::string& glue);

// Turns user input into the form used in our data files:
// lowercase, trimmed, single spaces, no strange punctuation.  "  Green   ONION! " -> "green onion"
std::string normalizeName(const std::string& text);

// Very small English plural -> singular rules: tomatoes -> tomato, berries -> berry, eggs -> egg.
std::string singularize(const std::string& word);

// Edit distance between two words (how many single-letter changes turn a into b).
// Used to understand typos such as "tomatoe" or "chiken".
int levenshtein(const std::string& a, const std::string& b);

// Formats 12500 as "12,500".
std::string formatThousands(long long value);

// Safe conversion; returns false instead of crashing on bad input such as "12abc".
bool parseInt(const std::string& text, int& result);

// ---------- dates (always "YYYY-MM-DD") ----------
bool isValidDate(const std::string& date);
std::string todayDate();
// Number of days from 'from' to 'to' (negative if 'to' is earlier). Both must be valid.
int daysBetween(const std::string& from, const std::string& to);
std::string addDays(const std::string& date, int days);

#endif
