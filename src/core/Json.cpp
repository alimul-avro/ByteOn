#include "Json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace byteon {

namespace {
const JsonValue kNullValue{};
const JsonValue::Array kEmptyArray{};
const JsonValue::Object kEmptyObject{};

void AppendEscaped(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    out.push_back('"');
}

void DumpImpl(const JsonValue& v, std::string& out, int indent, int depth) {
    switch (v.GetType()) {
    case JsonValue::Type::Null:
        out += "null";
        break;
    case JsonValue::Type::Bool:
        out += (v.AsBool() ? "true" : "false");
        break;
    case JsonValue::Type::Number: {
        double d = v.AsDouble();
        if (!std::isfinite(d)) {
            out += "null";
            break;
        }
        double intPart = 0.0;
        if (std::modf(d, &intPart) == 0.0 && d >= -9007199254740992.0 && d <= 9007199254740992.0) {
            std::ostringstream oss;
            oss << static_cast<int64_t>(intPart);
            out += oss.str();
        } else {
            std::ostringstream oss;
            oss.precision(12);
            oss << d;
            out += oss.str();
        }
        break;
    }
    case JsonValue::Type::String:
        AppendEscaped(out, v.AsString());
        break;
    case JsonValue::Type::Array: {
        const auto& arr = v.AsArray();
        if (arr.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        for (size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) out.push_back(',');
            if (indent > 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>((depth + 1) * indent), ' ');
            }
            DumpImpl(arr[i], out, indent, depth + 1);
        }
        if (indent > 0) {
            out.push_back('\n');
            out.append(static_cast<size_t>(depth * indent), ' ');
        }
        out.push_back(']');
        break;
    }
    case JsonValue::Type::Object: {
        const auto& obj = v.AsObject();
        if (obj.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        size_t idx = 0;
        for (const auto& [k, val] : obj) {
            if (idx++ > 0) out.push_back(',');
            if (indent > 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>((depth + 1) * indent), ' ');
            }
            AppendEscaped(out, k);
            out += (indent > 0) ? ": " : ":";
            DumpImpl(val, out, indent, depth + 1);
        }
        if (indent > 0) {
            out.push_back('\n');
            out.append(static_cast<size_t>(depth * indent), ' ');
        }
        out.push_back('}');
        break;
    }
    }
}

class Parser {
public:
    explicit Parser(const std::string& s) : src_(s) {}

    std::optional<JsonValue> ParseRoot(std::string* err) {
        SkipWs();
        auto val = ParseValue(err);
        if (!val) return std::nullopt;
        SkipWs();
        if (pos_ != src_.size()) {
            if (err) *err = "Unexpected trailing characters at position " + std::to_string(pos_);
            return std::nullopt;
        }
        return val;
    }

private:
    void SkipWs() {
        while (pos_ < src_.size()) {
            unsigned char c = static_cast<unsigned char>(src_[pos_]);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    std::optional<uint32_t> ParseHex4() {
        if (pos_ + 4 > src_.size()) return std::nullopt;
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            char c = src_[pos_++];
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
            else return std::nullopt;
        }
        return val;
    }

    std::optional<std::string> ParseString(std::string* err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            if (err) *err = "Expected '\"'";
            return std::nullopt;
        }
        ++pos_;
        std::string out;
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    if (err) *err = "Unterminated escape";
                    return std::nullopt;
                }
                char esc = src_[pos_++];
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    auto cp = ParseHex4();
                    if (!cp) {
                        if (err) *err = "Invalid unicode escape";
                        return std::nullopt;
                    }
                    uint32_t code = *cp;
                    if (code >= 0xD800 && code <= 0xDBFF && pos_ + 2 <= src_.size() &&
                        src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        auto low = ParseHex4();
                        if (low && *low >= 0xDC00 && *low <= 0xDFFF) {
                            code = 0x10000 + (((code - 0xD800) << 10) | (*low - 0xDC00));
                        }
                    }
                    AppendUtf8(out, code);
                    break;
                }
                default:
                    if (err) *err = "Unknown escape sequence";
                    return std::nullopt;
                }
            } else {
                out.push_back(c);
            }
        }
        if (err) *err = "Unterminated string";
        return std::nullopt;
    }

    std::optional<JsonValue> ParseValue(std::string* err) {
        SkipWs();
        if (pos_ >= src_.size()) {
            if (err) *err = "Unexpected end of input";
            return std::nullopt;
        }
        char c = src_[pos_];
        if (c == '"') {
            auto s = ParseString(err);
            if (!s) return std::nullopt;
            return JsonValue(std::move(*s));
        }
        if (c == '{') {
            ++pos_;
            JsonValue::Object obj;
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return JsonValue(std::move(obj));
            }
            while (pos_ < src_.size()) {
                SkipWs();
                auto key = ParseString(err);
                if (!key) return std::nullopt;
                SkipWs();
                if (pos_ >= src_.size() || src_[pos_] != ':') {
                    if (err) *err = "Expected ':' in object";
                    return std::nullopt;
                }
                ++pos_;
                auto val = ParseValue(err);
                if (!val) return std::nullopt;
                obj[std::move(*key)] = std::move(*val);
                SkipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == '}') {
                    ++pos_;
                    return JsonValue(std::move(obj));
                }
                if (err) *err = "Expected ',' or '}' in object";
                return std::nullopt;
            }
            if (err) *err = "Unterminated object";
            return std::nullopt;
        }
        if (c == '[') {
            ++pos_;
            JsonValue::Array arr;
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return JsonValue(std::move(arr));
            }
            while (pos_ < src_.size()) {
                auto val = ParseValue(err);
                if (!val) return std::nullopt;
                arr.push_back(std::move(*val));
                SkipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == ']') {
                    ++pos_;
                    return JsonValue(std::move(arr));
                }
                if (err) *err = "Expected ',' or ']' in array";
                return std::nullopt;
            }
            if (err) *err = "Unterminated array";
            return std::nullopt;
        }
        if (src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return JsonValue(true);
        }
        if (src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return JsonValue(false);
        }
        if (src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return JsonValue(nullptr);
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* start = src_.c_str() + pos_;
            char* endPtr = nullptr;
            double d = std::strtod(start, &endPtr);
            if (endPtr == start) {
                if (err) *err = "Invalid number";
                return std::nullopt;
            }
            pos_ = static_cast<size_t>(endPtr - src_.c_str());
            return JsonValue(d);
        }
        if (err) *err = std::string("Unexpected token '") + c + "'";
        return std::nullopt;
    }

    const std::string& src_;
    size_t pos_ = 0;
};
} // namespace

JsonValue::Type JsonValue::GetType() const {
    if (std::holds_alternative<std::monostate>(data_)) return Type::Null;
    if (std::holds_alternative<bool>(data_)) return Type::Bool;
    if (std::holds_alternative<double>(data_)) return Type::Number;
    if (std::holds_alternative<std::string>(data_)) return Type::String;
    if (std::holds_alternative<Array>(data_)) return Type::Array;
    return Type::Object;
}

bool JsonValue::AsBool(bool def) const {
    if (auto* p = std::get_if<bool>(&data_)) return *p;
    return def;
}

double JsonValue::AsDouble(double def) const {
    if (auto* p = std::get_if<double>(&data_)) return *p;
    return def;
}

int JsonValue::AsInt(int def) const {
    if (auto* p = std::get_if<double>(&data_)) return static_cast<int>(*p);
    return def;
}

uint32_t JsonValue::AsUInt(uint32_t def) const {
    if (auto* p = std::get_if<double>(&data_)) return (*p >= 0.0) ? static_cast<uint32_t>(*p) : def;
    return def;
}

int64_t JsonValue::AsInt64(int64_t def) const {
    if (auto* p = std::get_if<double>(&data_)) return static_cast<int64_t>(*p);
    return def;
}

uint64_t JsonValue::AsUInt64(uint64_t def) const {
    if (auto* p = std::get_if<double>(&data_)) return (*p >= 0.0) ? static_cast<uint64_t>(*p) : def;
    return def;
}

std::string JsonValue::AsString(const std::string& def) const {
    if (auto* p = std::get_if<std::string>(&data_)) return *p;
    return def;
}

const JsonValue::Array& JsonValue::AsArray() const {
    if (auto* p = std::get_if<Array>(&data_)) return *p;
    return kEmptyArray;
}

JsonValue::Array& JsonValue::AsArrayMutable() {
    if (!IsArray()) data_ = Array{};
    return std::get<Array>(data_);
}

const JsonValue::Object& JsonValue::AsObject() const {
    if (auto* p = std::get_if<Object>(&data_)) return *p;
    return kEmptyObject;
}

JsonValue::Object& JsonValue::AsObjectMutable() {
    if (!IsObject()) data_ = Object{};
    return std::get<Object>(data_);
}

bool JsonValue::Has(const std::string& key) const {
    if (auto* p = std::get_if<Object>(&data_)) {
        return p->find(key) != p->end();
    }
    return false;
}

const JsonValue& JsonValue::Get(const std::string& key) const {
    if (auto* p = std::get_if<Object>(&data_)) {
        auto it = p->find(key);
        if (it != p->end()) return it->second;
    }
    return kNullValue;
}

void JsonValue::Set(const std::string& key, JsonValue val) {
    AsObjectMutable()[key] = std::move(val);
}

void JsonValue::Push(JsonValue val) {
    AsArrayMutable().push_back(std::move(val));
}

std::string JsonValue::Dump(int indent) const {
    std::string out;
    DumpImpl(*this, out, indent, 0);
    return out;
}

std::optional<JsonValue> JsonValue::Parse(const std::string& text, std::string* err) {
    // Strip UTF-8 BOM if present
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        std::string trimmed = text.substr(3);
        Parser parser(trimmed);
        return parser.ParseRoot(err);
    }
    Parser parser(text);
    return parser.ParseRoot(err);
}

} // namespace byteon
