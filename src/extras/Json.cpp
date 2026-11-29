// ThreeDS - JSON parser / writer (own implementation, MIT).
#include "three/extras/Json.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace three {

static const Json& nullJson() {
    static const Json n;
    return n;
}

size_t Json::size() const {
    if (type_ == Type::Array) return arr_.size();
    if (type_ == Type::Object) return obj_.size();
    return 0;
}

const Json& Json::operator[](size_t index) const {
    if (type_ != Type::Array || index >= arr_.size()) return nullJson();
    return arr_[index];
}

const Json& Json::operator[](const char* key) const {
    if (type_ != Type::Object) return nullJson();
    for (const Member& m : obj_)
        if (m.key == key) return m.value;
    return nullJson();
}

Json& Json::operator[](const char* key) {
    if (type_ == Type::Null) type_ = Type::Object;
    for (Member& m : obj_)
        if (m.key == key) return m.value;
    obj_.push_back(Member{key, Json()});
    return obj_.back().value;
}

bool Json::has(const char* key) const {
    if (type_ != Type::Object) return false;
    for (const Member& m : obj_)
        if (m.key == key) return true;
    return false;
}

void Json::push(Json value) {
    if (type_ == Type::Null) type_ = Type::Array;
    if (type_ == Type::Array) arr_.push_back(std::move(value));
}

// ------------------------------------------------------------------------------------- parser
namespace {

struct Parser {
    const char* p;
    const char* end;
    const char* begin;
    std::string* error;
    bool failed = false;

    void fail(const char* msg) {
        if (failed) return;
        failed = true;
        if (error) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "JSON: %s at byte %d", msg, (int)(p - begin));
            *error = buf;
        }
    }
    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    }
    static void utf8(std::string& s, unsigned cp) {
        if (cp < 0x80) {
            s += (char)cp;
        } else if (cp < 0x800) {
            s += (char)(0xC0 | (cp >> 6));
            s += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += (char)(0xE0 | (cp >> 12));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        } else {
            s += (char)(0xF0 | (cp >> 18));
            s += (char)(0x80 | ((cp >> 12) & 0x3F));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        }
    }
    bool hex4(unsigned& v) {
        if (end - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool str(std::string& out) {
        // p at the opening quote
        p++;
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) break;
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
                        if (!hex4(cp)) { fail("bad \\u escape"); return false; }
                        if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                            p += 2;
                            unsigned lo;
                            if (!hex4(lo)) { fail("bad surrogate"); return false; }
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        utf8(out, cp);
                        break;
                    }
                    default: fail("bad escape"); return false;
                }
            } else {
                out += c;
            }
        }
        fail("unterminated string");
        return false;
    }
    Json value(int depth) {
        if (depth > 256) { fail("nesting too deep"); return Json(); }
        ws();
        if (p >= end) { fail("unexpected end"); return Json(); }
        char c = *p;
        if (c == '{') {
            p++;
            Json o = Json::object();
            ws();
            if (p < end && *p == '}') { p++; return o; }
            while (!failed) {
                ws();
                if (p >= end || *p != '"') { fail("expected key"); break; }
                std::string key;
                if (!str(key)) break;
                ws();
                if (p >= end || *p != ':') { fail("expected ':'"); break; }
                p++;
                o.members().push_back(Json::Member{std::move(key), value(depth + 1)});
                ws();
                if (p < end && *p == ',') { p++; continue; }
                if (p < end && *p == '}') { p++; break; }
                fail("expected ',' or '}'");
            }
            return o;
        }
        if (c == '[') {
            p++;
            Json a = Json::array();
            ws();
            if (p < end && *p == ']') { p++; return a; }
            while (!failed) {
                a.elements().push_back(value(depth + 1));
                ws();
                if (p < end && *p == ',') { p++; continue; }
                if (p < end && *p == ']') { p++; break; }
                fail("expected ',' or ']'");
            }
            return a;
        }
        if (c == '"') {
            std::string s;
            str(s);
            return Json(std::move(s));
        }
        if (c == 't' && end - p >= 4 && std::memcmp(p, "true", 4) == 0) { p += 4; return Json(true); }
        if (c == 'f' && end - p >= 5 && std::memcmp(p, "false", 5) == 0) { p += 5; return Json(false); }
        if (c == 'n' && end - p >= 4 && std::memcmp(p, "null", 4) == 0) { p += 4; return Json(); }
        if (c == '-' || (c >= '0' && c <= '9')) {
            // copy the number token (strtod needs a terminated string)
            char buf[64];
            int n = 0;
            while (p < end && n < 63) {
                char d = *p;
                if ((d >= '0' && d <= '9') || d == '-' || d == '+' || d == '.' || d == 'e' || d == 'E') buf[n++] = d, p++;
                else break;
            }
            buf[n] = 0;
            char* e = nullptr;
            double v = std::strtod(buf, &e);
            if (e == buf) { fail("bad number"); return Json(); }
            return Json(v);
        }
        fail("unexpected character");
        return Json();
    }
};

}  // namespace

Json Json::parse(const char* text, size_t length, std::string* error) {
    Parser ps{text, text + length, text, error};
    // skip a UTF-8 BOM
    if (length >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) ps.p += 3;
    Json v = ps.value(0);
    if (!ps.failed) {
        ps.ws();
        if (ps.p != ps.end) ps.fail("trailing characters");
    }
    if (ps.failed) return Json();
    return v;
}

// ------------------------------------------------------------------------------------- writer
static void dumpString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof(b), "\\u%04x", c);
                    out += b;
                } else {
                    out += (char)c;
                }
        }
    }
    out += '"';
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    auto nl = [&](int d) {
        if (indent <= 0) return;
        out += '\n';
        out.append((size_t)(indent * d), ' ');
    };
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += num_ != 0.0 ? "true" : "false"; break;
        case Type::Number: {
            char b[32];
            if (std::isfinite(num_) && num_ == std::floor(num_) && std::fabs(num_) < 1e15) std::snprintf(b, sizeof(b), "%lld", (long long)num_);
            else if (std::isfinite(num_)) std::snprintf(b, sizeof(b), "%.9g", num_);
            else std::snprintf(b, sizeof(b), "null");
            out += b;
            break;
        }
        case Type::String: dumpString(out, str_); break;
        case Type::Array:
            out += '[';
            for (size_t i = 0; i < arr_.size(); i++) {
                if (i) out += ',';
                nl(depth + 1);
                arr_[i].dumpTo(out, indent, depth + 1);
            }
            if (!arr_.empty()) nl(depth);
            out += ']';
            break;
        case Type::Object:
            out += '{';
            for (size_t i = 0; i < obj_.size(); i++) {
                if (i) out += ',';
                nl(depth + 1);
                dumpString(out, obj_[i].key);
                out += indent > 0 ? ": " : ":";
                obj_[i].value.dumpTo(out, indent, depth + 1);
            }
            if (!obj_.empty()) nl(depth);
            out += '}';
            break;
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

bool base64Decode(const char* text, size_t length, std::vector<unsigned char>& out) {
    static signed char table[256];
    static bool init = false;
    if (!init) {
        std::memset(table, -1, sizeof(table));
        const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; i++) table[(unsigned char)a[i]] = (signed char)i;
        table[(unsigned char)'-'] = 62;  // URL-safe variants
        table[(unsigned char)'_'] = 63;
        init = true;
    }
    out.clear();
    out.reserve(length / 4 * 3);
    unsigned acc = 0;
    int bits = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c == '=') break;
        if (c == '\n' || c == '\r' || c == ' ') continue;
        int v = table[c];
        if (v < 0) return false;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((unsigned char)((acc >> bits) & 0xFF));
        }
    }
    return true;
}

}  // namespace three
