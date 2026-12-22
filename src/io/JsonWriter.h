// Small JSON document writer (no external dependencies).
#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace ctfak {

class JsonValue;
using JsonPtr = std::shared_ptr<JsonValue>;

class JsonValue {
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    Type type = Type::Null;
    bool boolValue = false;
    int64_t intValue = 0;
    double doubleValue = 0;
    std::string stringValue;
    std::vector<JsonPtr> array;
    std::vector<std::pair<std::string, JsonPtr>> members; // preserves insertion order

    static JsonPtr makeNull();
    static JsonPtr makeBool(bool v);
    static JsonPtr makeInt(int64_t v);
    static JsonPtr makeDouble(double v);
    static JsonPtr makeString(const std::string& v);
    static JsonPtr makeArray();
    static JsonPtr makeObject();

    JsonPtr& operator[](const std::string& key);              // object member access (creates)
    void set(const std::string& key, JsonPtr v);              // object member assign
    void push(JsonPtr v) { array.push_back(std::move(v)); }   // array append

    void serialize(std::string& out, int indent = 0) const;
    std::string dump() const { std::string s; serialize(s); return s; }

    // Non-creating member lookup (0 when absent / not an object).
    const JsonPtr* find(const std::string& key) const;
    std::string getString(const std::string& key, const std::string& fallback = "") const;
    int64_t getInt(const std::string& key, int64_t fallback = 0) const;
    bool getBool(const std::string& key, bool fallback = false) const;

    // Parse a JSON document. Returns nullptr and fills err on failure.
    static JsonPtr parse(const std::string& text, std::string& err);

private:
    static void escape(const std::string& s, std::string& out);
};

} // namespace ctfak
