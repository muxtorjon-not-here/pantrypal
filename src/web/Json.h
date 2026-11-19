// Json.h
// A very small JSON writer so the C++ server can answer the browser.
// Example:
//   JsonWriter j;
//   j.beginObject().key("name").value("Plov").key("minutes").value(80).endObject();
//   j.str() == "{\"name\":\"Plov\",\"minutes\":80}"
#ifndef PANTRYPAL_JSON_H
#define PANTRYPAL_JSON_H

#include <string>
#include <vector>

std::string jsonEscape(const std::string& text);

class JsonWriter {
public:
    JsonWriter& beginObject();
    JsonWriter& endObject();
    JsonWriter& beginArray();
    JsonWriter& endArray();
    JsonWriter& key(const std::string& name);
    JsonWriter& value(const std::string& text);
    JsonWriter& value(const char* text);
    JsonWriter& value(int number);
    JsonWriter& value(long long number);
    JsonWriter& value(bool flag);
    JsonWriter& null();
    JsonWriter& stringArray(const std::vector<std::string>& items);
    const std::string& str() const { return out_; }

private:
    std::string out_;
    std::vector<bool> isFirst_; // one entry per open object/array
    bool afterKey_ = false;
    void separator();           // writes ',' between items when needed
};

#endif
