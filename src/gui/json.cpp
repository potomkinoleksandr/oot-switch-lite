#include "json.hpp"

#include <cstdlib>
#include <cstring>

namespace o2n::gui::json
{
namespace
{
const Value NONE;

struct Reader
{
    const char* p;
    const char* end;
    std::string error;
    int depth = 0;

    bool fail(const char* why)
    {
        if (error.empty()) {
            error = why;
        }
        return false;
    }

    void space()
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
            p++;
        }
    }

    bool literal(const char* word)
    {
        size_t n = std::strlen(word);
        if ((size_t)(end - p) < n || std::memcmp(p, word, n) != 0) {
            return fail("unknown word");
        }
        p += n;
        return true;
    }

    static void utf8(std::string& out, unsigned cp)
    {
        if (cp < 0x80) {
            out += (char)cp;
        } else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool hex4(unsigned& cp)
    {
        if (end - p < 4) {
            return fail("short \\u escape");
        }
        cp = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p++;
            cp <<= 4;
            if (c >= '0' && c <= '9') {
                cp |= (unsigned)(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                cp |= (unsigned)(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                cp |= (unsigned)(c - 'A' + 10);
            } else {
                return fail("bad \\u escape");
            }
        }
        return true;
    }

    bool string(std::string& out)
    {
        p++; // the opening quote
        while (p < end) {
            char c = *p++;
            if (c == '"') {
                return true;
            }
            if ((unsigned char)c < 0x20) {
                return fail("control character in a string");
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p >= end) {
                break;
            }
            char e = *p++;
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
                    unsigned cp;
                    if (!hex4(cp)) {
                        return false;
                    }
                    if (cp >= 0xD800 && cp < 0xDC00) {
                        unsigned lo;
                        if (end - p < 6 || p[0] != '\\' || p[1] != 'u') {
                            return fail("lone surrogate");
                        }
                        p += 2;
                        if (!hex4(lo) || lo < 0xDC00 || lo >= 0xE000) {
                            return fail("bad surrogate pair");
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp < 0xE000) {
                        return fail("lone surrogate");
                    }
                    utf8(out, cp);
                    break;
                }
                default: return fail("bad escape");
            }
        }
        return fail("unterminated string");
    }

    bool number(Value& v)
    {
        const char* start = p;
        if (p < end && *p == '-') {
            p++;
        }
        bool digits = false;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' ||
                           *p == '+' || *p == '-')) {
            digits = true;
            p++;
        }
        if (!digits) {
            return fail("bad number");
        }
        std::string t(start, p);
        char* stop = nullptr;
        v.type = Value::Type::Number;
        v.n = std::strtod(t.c_str(), &stop);
        if (!stop || *stop) {
            return fail("bad number");
        }
        return true;
    }

    bool value(Value& v)
    {
        space();
        if (p >= end) {
            return fail("unexpected end");
        }
        if (++depth > 64) {
            return fail("nested too deeply");
        }
        bool ok = true;
        switch (*p) {
            case 'n': ok = literal("null"); break;
            case 't':
                ok = literal("true");
                v.type = Value::Type::Bool;
                v.b = true;
                break;
            case 'f':
                ok = literal("false");
                v.type = Value::Type::Bool;
                break;
            case '"':
                v.type = Value::Type::String;
                ok = string(v.s);
                break;
            case '[':
                v.type = Value::Type::Array;
                p++;
                space();
                if (p < end && *p == ']') {
                    p++;
                    break;
                }
                for (;;) {
                    v.a.emplace_back();
                    if (!value(v.a.back())) {
                        return false;
                    }
                    space();
                    if (p < end && *p == ',') {
                        p++;
                        continue;
                    }
                    if (p < end && *p == ']') {
                        p++;
                        break;
                    }
                    return fail("expected , or ]");
                }
                break;
            case '{':
                v.type = Value::Type::Object;
                p++;
                space();
                if (p < end && *p == '}') {
                    p++;
                    break;
                }
                for (;;) {
                    space();
                    if (p >= end || *p != '"') {
                        return fail("expected a key");
                    }
                    std::string key;
                    if (!string(key)) {
                        return false;
                    }
                    space();
                    if (p >= end || *p != ':') {
                        return fail("expected :");
                    }
                    p++;
                    v.o.emplace_back(std::move(key), Value());
                    if (!value(v.o.back().second)) {
                        return false;
                    }
                    space();
                    if (p < end && *p == ',') {
                        p++;
                        continue;
                    }
                    if (p < end && *p == '}') {
                        p++;
                        break;
                    }
                    return fail("expected , or }");
                }
                break;
            default: ok = number(v);
        }
        depth--;
        return ok;
    }
};
}

const Value& Value::operator[](const std::string& key) const
{
    if (type == Type::Object) {
        for (const auto& kv : o) {
            if (kv.first == key) {
                return kv.second;
            }
        }
    }
    return NONE;
}

const Value& Value::operator[](size_t index) const
{
    return type == Type::Array && index < a.size() ? a[index] : NONE;
}

bool Value::has(const std::string& key) const
{
    return &(*this)[key] != &NONE;
}

std::string Value::str(const std::string& def) const
{
    return type == Type::String ? s : def;
}

double Value::num(double def) const
{
    return type == Type::Number ? n : def;
}

bool Value::truthy() const
{
    switch (type) {
        case Type::Bool: return b;
        case Type::Number: return n != 0;
        case Type::String: return !s.empty();
        case Type::Array: return !a.empty();
        case Type::Object: return !o.empty();
        default: return false;
    }
}

size_t Value::size() const
{
    return type == Type::Array ? a.size() : type == Type::Object ? o.size() : 0;
}

bool parse(const std::string& text, Value& out, std::string* error)
{
    Reader r{text.data(), text.data() + text.size(), {}};
    out = Value();
    bool ok = r.value(out);
    if (ok) {
        r.space();
        if (r.p != r.end) {
            ok = r.fail("text after the value");
        }
    }
    if (!ok && error) {
        *error = r.error;
    }
    return ok;
}
}
