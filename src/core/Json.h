#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace byteon {

class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue>;

    enum class Type { Null, Bool, Number, String, Array, Object };

    JsonValue() : data_(std::monostate{}) {}
    JsonValue(std::nullptr_t) : data_(std::monostate{}) {}
    JsonValue(bool b) : data_(b) {}
    JsonValue(int i) : data_(static_cast<double>(i)) {}
    JsonValue(uint32_t u) : data_(static_cast<double>(u)) {}
    JsonValue(int64_t i) : data_(static_cast<double>(i)) {}
    JsonValue(uint64_t u) : data_(static_cast<double>(u)) {}
    JsonValue(double d) : data_(d) {}
    JsonValue(const char* s) : data_(std::string(s ? s : "")) {}
    JsonValue(std::string s) : data_(std::move(s)) {}
    JsonValue(Array arr) : data_(std::move(arr)) {}
    JsonValue(Object obj) : data_(std::move(obj)) {}

    static JsonValue MakeObject() { return JsonValue(Object{}); }
    static JsonValue MakeArray() { return JsonValue(Array{}); }

    Type GetType() const;
    bool IsNull() const { return std::holds_alternative<std::monostate>(data_); }
    bool IsBool() const { return std::holds_alternative<bool>(data_); }
    bool IsNumber() const { return std::holds_alternative<double>(data_); }
    bool IsString() const { return std::holds_alternative<std::string>(data_); }
    bool IsArray() const { return std::holds_alternative<Array>(data_); }
    bool IsObject() const { return std::holds_alternative<Object>(data_); }

    bool AsBool(bool def = false) const;
    double AsDouble(double def = 0.0) const;
    int AsInt(int def = 0) const;
    uint32_t AsUInt(uint32_t def = 0) const;
    int64_t AsInt64(int64_t def = 0) const;
    uint64_t AsUInt64(uint64_t def = 0) const;
    std::string AsString(const std::string& def = "") const;

    const Array& AsArray() const;
    Array& AsArrayMutable();
    const Object& AsObject() const;
    Object& AsObjectMutable();

    bool Has(const std::string& key) const;
    const JsonValue& Get(const std::string& key) const;
    void Set(const std::string& key, JsonValue val);
    void Push(JsonValue val);

    std::string Dump(int indent = 2) const;
    static std::optional<JsonValue> Parse(const std::string& text, std::string* err = nullptr);

private:
    std::variant<std::monostate, bool, double, std::string, Array, Object> data_;
};

} // namespace byteon
