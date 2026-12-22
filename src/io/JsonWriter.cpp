#include "JsonWriter.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>     // std::to_string (MSVC does not leak it transitively)

namespace ctfak {

JsonPtr JsonValue::makeNull() { return std::make_shared<JsonValue>(); }
JsonPtr JsonValue::makeBool(bool v) {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::Bool;
    j->boolValue = v;
    return j;
}
JsonPtr JsonValue::makeInt(int64_t v) {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::Int;
    j->intValue = v;
    return j;
}
JsonPtr JsonValue::makeDouble(double v) {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::Double;
    j->doubleValue = v;
    return j;
}
JsonPtr JsonValue::makeString(const std::string& v) {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::String;
    j->stringValue = v;
    return j;
}
JsonPtr JsonValue::makeArray() {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::Array;
    return j;
}
JsonPtr JsonValue::makeObject() {
    auto j = std::make_shared<JsonValue>();
    j->type = Type::Object;
    return j;
}

JsonPtr& JsonValue::operator[](const std::string& key) {
    for (auto& kv : members)
        if (kv.first == key) return kv.second;
    members.emplace_back(key, makeNull());
    return members.back().second;
}

void JsonValue::set(const std::string& key, JsonPtr v) {
    for (auto& kv : members) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return;
        }
    }
    members.emplace_back(key, std::move(v));
}

void JsonValue::escape(const std::string& s, std::string& out) {
    for (unsigned char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
}

const JsonPtr* JsonValue::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : members)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

std::string JsonValue::getString(const std::string& key, const std::string& fallback) const {
    const JsonPtr* v = find(key);
    return (v && (*v)->type == Type::String) ? (*v)->stringValue : fallback;
}

int64_t JsonValue::getInt(const std::string& key, int64_t fallback) const {
    const JsonPtr* v = find(key);
    if (v && (*v)->type == Type::Int) return (*v)->intValue;
    if (v && (*v)->type == Type::Double) return static_cast<int64_t>((*v)->doubleValue);
    return fallback;
}

bool JsonValue::getBool(const std::string& key, bool fallback) const {
    const JsonPtr* v = find(key);
    return (v && (*v)->type == Type::Bool) ? (*v)->boolValue : fallback;
}

namespace {

class JsonParser {
public:
    JsonParser(const std::string& text, std::string& err) : s_(text), err_(err) {}

    JsonPtr parseDocument() {
        skipWs();
        JsonPtr v = parseValue(0);
        if (!v) return nullptr;
        skipWs();
        if (pos_ != s_.size()) return fail("trailing characters after document");
        return v;
    }

private:
    JsonPtr fail(const std::string& msg) {
        if (err_.empty()) err_ = msg + " at offset " + std::to_string(pos_);
        return nullptr;
    }
    void skipWs() {
        while (pos_ < s_.size() &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r'))
            ++pos_;
    }
    bool consume(char c) {
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == c) { ++pos_; return true; }
        return false;
    }
    bool expectLit(const char* lit) {
        size_t n = std::strlen(lit);
        if (s_.compare(pos_, n, lit) == 0) { pos_ += n; return true; }
        return false;
    }

    JsonPtr parseValue(int depth) {
        if (depth > 128) return fail("nesting too deep");
        skipWs();
        if (pos_ >= s_.size()) return fail("unexpected end of input");
        char c = s_[pos_];
        if (c == '{') return parseObject(depth);
        if (c == '[') return parseArray(depth);
        if (c == '"') {
            std::string str;
            if (!parseString(str)) return nullptr;
            return JsonValue::makeString(str);
        }
        if (expectLit("true")) return JsonValue::makeBool(true);
        if (expectLit("false")) return JsonValue::makeBool(false);
        if (expectLit("null")) return JsonValue::makeNull();
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber();
        return fail("unexpected character");
    }

    JsonPtr parseObject(int depth) {
        ++pos_; // {
        auto obj = JsonValue::makeObject();
        if (consume('}')) return obj;
        while (true) {
            skipWs();
            std::string key;
            if (pos_ >= s_.size() || s_[pos_] != '"' || !parseString(key)) return fail("expected object key");
            if (!consume(':')) return fail("expected ':'");
            JsonPtr v = parseValue(depth + 1);
            if (!v) return nullptr;
            obj->set(key, std::move(v));
            if (consume('}')) break;
            if (!consume(',')) return fail("expected ',' or '}'");
        }
        return obj;
    }

    JsonPtr parseArray(int depth) {
        ++pos_; // [
        auto arr = JsonValue::makeArray();
        if (consume(']')) return arr;
        while (true) {
            JsonPtr v = parseValue(depth + 1);
            if (!v) return nullptr;
            arr->push(std::move(v));
            if (consume(']')) break;
            if (!consume(',')) return fail("expected ',' or ']'");
        }
        return arr;
    }

    static void appendUtf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool parseHex4(uint32_t& cp) {
        if (pos_ + 4 > s_.size()) return false;
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            cp <<= 4;
            if (c >= '0' && c <= '9') cp |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') cp |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') cp |= uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') { out += c; continue; }
            if (pos_ >= s_.size()) return false;
            char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) { // high surrogate
                        if (pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t lo;
                            if (!parseHex4(lo)) return false;
                            if (lo >= 0xDC00 && lo <= 0xDFFF)
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            else return false;
                        } else return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    JsonPtr parseNumber() {
        size_t start = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') return fail("bad number");
        if (s_[pos_] == '0') { ++pos_; }
        else while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        bool isDouble = false;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            isDouble = true; ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') return fail("bad fraction");
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            isDouble = true; ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') return fail("bad exponent");
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        std::string tok = s_.substr(start, pos_ - start);
        if (isDouble) return JsonValue::makeDouble(std::strtod(tok.c_str(), nullptr));
        try {
            return JsonValue::makeInt(std::stoll(tok));
        } catch (...) {
            return JsonValue::makeDouble(std::strtod(tok.c_str(), nullptr));
        }
    }

    const std::string& s_;
    std::string& err_;
    size_t pos_ = 0;
};

} // namespace

JsonPtr JsonValue::parse(const std::string& text, std::string& err) {
    JsonParser p(text, err);
    return p.parseDocument();
}

void JsonValue::serialize(std::string& out, int indent) const {
    std::string pad(indent * 2, ' ');
    std::string padInner((indent + 1) * 2, ' ');
    switch (type) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += boolValue ? "true" : "false"; break;
        case Type::Int: out += std::to_string(intValue); break;
        case Type::Double: {
            if (std::isfinite(doubleValue)) {
                char buf[64];
                snprintf(buf, sizeof(buf), "%.17g", doubleValue);
                out += buf;
            } else {
                out += "null";
            }
            break;
        }
        case Type::String:
            out += '"';
            escape(stringValue, out);
            out += '"';
            break;
        case Type::Array: {
            out += "[";
            if (!array.empty()) {
                out += "\n";
                for (size_t i = 0; i < array.size(); ++i) {
                    out += padInner;
                    if (array[i]) array[i]->serialize(out, indent + 1);
                    else out += "null";
                    if (i + 1 < array.size()) out += ",";
                    out += "\n";
                }
                out += pad;
            }
            out += "]";
            break;
        }
        case Type::Object: {
            out += "{";
            if (!members.empty()) {
                out += "\n";
                for (size_t i = 0; i < members.size(); ++i) {
                    out += padInner;
                    out += '"';
                    escape(members[i].first, out);
                    out += "\": ";
                    if (members[i].second) members[i].second->serialize(out, indent + 1);
                    else out += "null";
                    if (i + 1 < members.size()) out += ",";
                    out += "\n";
                }
                out += pad;
            }
            out += "}";
            break;
        }
    }
}

} // namespace ctfak
