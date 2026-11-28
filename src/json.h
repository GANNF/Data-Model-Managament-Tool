#pragma once

#include <string>
#include <vector>
#include <utility>
#include <cstdint>
#include <climits>
#include <cmath>

namespace json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() : type_(Type::Null) {}
    Value(std::nullptr_t) : type_(Type::Null) {}
    Value(bool v) : type_(Type::Bool), bool_(v) {}
    Value(int v) : type_(Type::Number), number_((double)v) {}
    Value(long long v) : type_(Type::Number), number_((double)v) {}
    Value(double v) : type_(Type::Number), number_(v) {}
    Value(const std::string& v) : type_(Type::String), string_(v) {}
    Value(const wchar_t* v);
    Value(const std::wstring& v);
    Value(std::wstring&& v);

    static Value array() { Value v; v.type_ = Type::Array; return v; }
    static Value object() { Value v; v.type_ = Type::Object; return v; }

    Type type() const { return type_; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    double asNumber(double def = 0.0) const { return type_ == Type::Number ? number_ : def; }
    long long asInt(long long def = 0) const {
        if (type_ != Type::Number || !std::isfinite(number_)) return def;
        if (number_ < (double)LLONG_MIN || number_ > (double)LLONG_MAX) return def;
        return (long long)number_;
    }
    std::wstring asString(const std::wstring& def = L"") const;
    const std::string& rawString() const { return string_; }

    const Array& items() const { return array_; }
    Array& items() { return array_; }
    const Object& members() const { return object_; }
    Object& members() { return object_; }
    size_t size() const { return type_ == Type::Array ? array_.size() : (type_ == Type::Object ? object_.size() : 0); }
    const Value* find(const std::string& key) const;
    Value& set(const std::string& key, Value v);
    Value& push(Value v);

    std::wstring getWString(const std::string& key, const std::wstring& def = L"") const;
    long long getInt(const std::string& key, long long def = 0) const;
    double getNumber(const std::string& key, double def = 0.0) const;
    bool getBool(const std::string& key, bool def = false) const;
    const Value* getArray(const std::string& key) const;

    std::string dump(bool pretty = true) const;

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;
};

bool parse(const std::string& text, Value& out, std::string& error);

} // namespace json
