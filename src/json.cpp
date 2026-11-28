#include "json.h"
#include "util.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <cerrno>

namespace json {

Value::Value(const wchar_t* v) : type_(Type::String), string_(dm::wideToUtf8(v ? v : L"")) {}
Value::Value(const std::wstring& v) : type_(Type::String), string_(dm::wideToUtf8(v)) {}
Value::Value(std::wstring&& v) : type_(Type::String), string_(dm::wideToUtf8(v)) {}

std::wstring Value::asString(const std::wstring& def) const {
    if (type_ != Type::String) return def;
    return dm::utf8ToWide(string_);
}

const Value* Value::find(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    for (const auto& kv : object_) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

Value& Value::set(const std::string& key, Value v) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        array_.clear();
        object_.clear();
    }
    for (auto& kv : object_) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return kv.second;
        }
    }
    object_.emplace_back(key, std::move(v));
    return object_.back().second;
}

Value& Value::push(Value v) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        object_.clear();
    }
    array_.push_back(std::move(v));
    return array_.back();
}

std::wstring Value::getWString(const std::string& key, const std::wstring& def) const {
    const Value* v = find(key);
    return (v && v->type_ == Type::String) ? dm::utf8ToWide(v->string_) : def;
}

long long Value::getInt(const std::string& key, long long def) const {
    const Value* v = find(key);
    return (v && v->type_ == Type::Number) ? (long long)v->number_ : def;
}

double Value::getNumber(const std::string& key, double def) const {
    const Value* v = find(key);
    return (v && v->type_ == Type::Number) ? v->number_ : def;
}

bool Value::getBool(const std::string& key, bool def) const {
    const Value* v = find(key);
    return (v && v->type_ == Type::Bool) ? v->bool_ : def;
}

const Value* Value::getArray(const std::string& key) const {
    const Value* v = find(key);
    return (v && v->type_ == Type::Array) ? v : nullptr;
}

namespace {

void appendUtf8(std::string& out, unsigned int cp) {
    if (cp <= 0x7F) {
        out.push_back((char)cp);
    } else if (cp <= 0x7FF) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

void escapeTo(std::string& out, const std::string& s) {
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
                    std::snprintf(buf, sizeof(buf), "\\u%04X", c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    out.push_back('"');
}

void indentTo(std::string& out, int depth) {
    out.append((size_t)depth * 2, ' ');
}

void dumpValue(std::string& out, const Value& v, bool pretty, int depth) {
    switch (v.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += v.asBool() ? "true" : "false"; break;
        case Value::Type::Number: {
            double d = v.asNumber();
            if (!std::isfinite(d)) { out += "0"; break; } // NaN/Inf would be unparsable
            bool integral = std::floor(d) == d && std::fabs(d) < 9.0e15;
            char buf[64];
            if (integral) {
                std::snprintf(buf, sizeof(buf), "%.0f", d);
            } else {
                std::snprintf(buf, sizeof(buf), "%.17g", d);
            }
            out += buf;
            break;
        }
        case Value::Type::String:
            escapeTo(out, v.rawString());
            break;
        case Value::Type::Array: {
            if (v.items().empty()) { out += "[]"; break; }
            out += pretty ? "[\n" : "[";
            for (size_t i = 0; i < v.items().size(); ++i) {
                if (pretty) indentTo(out, depth + 1);
                dumpValue(out, v.items()[i], pretty, depth + 1);
                if (i + 1 < v.items().size()) out += ",";
                if (pretty) out += "\n";
            }
            if (pretty) indentTo(out, depth);
            out += "]";
            break;
        }
        case Value::Type::Object: {
            if (v.members().empty()) { out += "{}"; break; }
            out += pretty ? "{\n" : "{";
            for (size_t i = 0; i < v.members().size(); ++i) {
                if (pretty) indentTo(out, depth + 1);
                escapeTo(out, v.members()[i].first);
                out += pretty ? ": " : ":";
                dumpValue(out, v.members()[i].second, pretty, depth + 1);
                if (i + 1 < v.members().size()) out += ",";
                if (pretty) out += "\n";
            }
            if (pretty) indentTo(out, depth);
            out += "}";
            break;
        }
    }
}

class Parser {
public:
    Parser(const std::string& text) : text_(text) {}

    bool run(Value& out, std::string& error) {
        if (text_.size() >= 3 && (unsigned char)text_[0] == 0xEF &&
            (unsigned char)text_[1] == 0xBB && (unsigned char)text_[2] == 0xBF) {
            pos_ = 3;
        }
        skipWs();
        if (!parseValue(out, 0)) {
            error = error_ + "（位置 " + std::to_string(pos_) + "）";
            return false;
        }
        skipWs();
        if (pos_ != text_.size()) {
            error = "JSON 末尾存在多余内容" + std::to_string(pos_);
            return false;
        }
        return true;
    }

private:
    void skipWs() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
            else break;
        }
    }

    bool fail(const char* msg) {
        if (error_.empty()) error_ = msg;
        return false;
    }

    bool parseHex4(unsigned int& v) {
        if (pos_ + 4 > text_.size()) return fail("Unicode 转义不完整");
        v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return fail("Unicode 转义字符非法");
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') return fail("期望字符串");
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            unsigned char c = (unsigned char)text_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= text_.size()) return fail("字符串转义不完整");
                char e = text_[pos_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned int cp = 0;
                        if (!parseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u')
                                return fail("缺少低代理项");
                            pos_ += 2;
                            unsigned int lo = 0;
                            if (!parseHex4(lo)) return false;
                            if (lo < 0xDC00 || lo > 0xDFFF) return fail("低代理项非法");
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            return fail("孤立的低代理项");
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail("未知字符串转义");
                }
            } else if (c < 0x20) {
                return fail("字符串含控制字符");
            } else {
                out.push_back((char)c);
            }
        }
        return fail("字符串未结束");
    }

    bool parseNumber(Value& out) {
        size_t start = pos_;
        if (pos_ < text_.size() && text_[pos_] == '-') ++pos_;
        if (pos_ >= text_.size()) return fail("数字不完整");
        if (text_[pos_] == '0') {
            ++pos_;
        } else if (text_[pos_] >= '1' && text_[pos_] <= '9') {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        } else {
            return fail("数字格式错误");
        }
        bool integral = true;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            integral = false;
            ++pos_;
            size_t digits = pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
            if (digits == pos_) return fail("小数部分缺失");
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            integral = false;
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            size_t digits = pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
            if (digits == pos_) return fail("指数部分缺失");
        }
        std::string num = text_.substr(start, pos_ - start);
        errno = 0;
        char* end = nullptr;
        double d = std::strtod(num.c_str(), &end);
        if (!end || *end) return fail("数字超出范围");
        if (errno == ERANGE) {
            // Overflow -> ±HUGE_VAL is a real range error; subnormal underflow is fine.
            if (d >= HUGE_VAL || d <= -HUGE_VAL) return fail("数字超出范围");
        }
        if (integral && d >= -9.2e18 && d <= 9.2e18 && std::fabs(d) < 9.007e15) {
            long long iv = (long long)d;
            out = Value(iv);
        } else {
            out = Value(d);
        }
        return true;
    }

    bool parseLiteral(const char* lit) {
        size_t n = std::strlen(lit);
        if (text_.compare(pos_, n, lit) != 0) return false;
        pos_ += n;
        return true;
    }

    bool parseValue(Value& out, int depth) {
        if (depth > 100) return fail("JSON 嵌套层级过深");
        skipWs();
        if (pos_ >= text_.size()) return fail("JSON 内容不完整");
        char c = text_[pos_];
        if (c == '{') {
            ++pos_;
            out = Value::object();
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == '}') { ++pos_; return true; }
            while (true) {
                skipWs();
                std::string key;
                if (!parseString(key)) return false;
                skipWs();
                if (pos_ >= text_.size() || text_[pos_] != ':') return fail("对象缺少冒号");
                ++pos_;
                Value v;
                if (!parseValue(v, depth + 1)) return false;
                out.set(key, std::move(v));
                skipWs();
                if (pos_ < text_.size() && text_[pos_] == ',') { ++pos_; continue; }
                if (pos_ < text_.size() && text_[pos_] == '}') { ++pos_; return true; }
                return fail("对象缺少逗号或右花括号");
            }
        } else if (c == '[') {
            ++pos_;
            out = Value::array();
            skipWs();
            if (pos_ < text_.size() && text_[pos_] == ']') { ++pos_; return true; }
            while (true) {
                Value v;
                if (!parseValue(v, depth + 1)) return false;
                out.push(std::move(v));
                skipWs();
                if (pos_ < text_.size() && text_[pos_] == ',') { ++pos_; continue; }
                if (pos_ < text_.size() && text_[pos_] == ']') { ++pos_; return true; }
                return fail("数组缺少逗号或右方括号");
            }
        } else if (c == '"') {
            std::string s;
            if (!parseString(s)) return false;
            out = Value(s);
            return true;
        } else if (c == 't' && parseLiteral("true")) {
            out = Value(true);
            return true;
        } else if (c == 'f' && parseLiteral("false")) {
            out = Value(false);
            return true;
        } else if (c == 'n' && parseLiteral("null")) {
            out = Value();
            return true;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            return parseNumber(out);
        }
        return fail("无法识别的 JSON 值");
    }

    const std::string& text_;
    size_t pos_ = 0;
    std::string error_;
};

} // namespace

std::string Value::dump(bool pretty) const {
    std::string out;
    out.reserve(4096);
    dumpValue(out, *this, pretty, 0);
    return out;
}

bool parse(const std::string& text, Value& out, std::string& error) {
    error.clear();
    Parser p(text);
    return p.run(out, error);
}

} // namespace json
