// ThreeDS - a small JSON DOM (parser + writer) used by GLTFLoader and for Object3D::userData.
// Own implementation (MIT, part of ThreeDS); no exceptions: parse errors are reported through
// the optional `error` string.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace three {

class Json {
public:
    enum class Type : unsigned char { Null, Bool, Number, String, Array, Object };
    struct Member;

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : type_(Type::Bool), num_(b ? 1.0 : 0.0) {}
    Json(int v) : type_(Type::Number), num_(v) {}
    Json(unsigned v) : type_(Type::Number), num_(v) {}
    Json(float v) : type_(Type::Number), num_(v) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(const char* s) : type_(Type::String), str_(s ? s : "") {}
    Json(std::string s) : type_(Type::String), str_(std::move(s)) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }
    // Parses UTF-8 JSON text. On failure returns null and sets *error (with the byte offset).
    static Json parse(const char* text, size_t length, std::string* error = nullptr);
    static Json parse(const std::string& text, std::string* error = nullptr) { return parse(text.data(), text.size(), error); }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    double number(double def = 0.0) const { return type_ == Type::Number || type_ == Type::Bool ? num_ : def; }
    float toFloat(float def = 0.0f) const { return (float)number(def); }
    int integer(int def = 0) const { return type_ == Type::Number || type_ == Type::Bool ? (int)num_ : def; }
    bool boolean(bool def = false) const { return type_ == Type::Bool || type_ == Type::Number ? num_ != 0.0 : def; }
    const std::string& string() const { return str_; }
    const char* c_str() const { return str_.c_str(); }

    // Arrays and objects
    size_t size() const;
    const Json& operator[](size_t index) const;   // null value when out of range / not an array
    const Json& operator[](int index) const { return (*this)[(size_t)index]; }
    const Json& operator[](const char* key) const; // null value when missing / not an object
    const Json& operator[](const std::string& key) const { return (*this)[key.c_str()]; }
    Json& operator[](const char* key);             // inserts (turns null into an object)
    Json& operator[](const std::string& key) { return (*this)[key.c_str()]; }
    bool has(const char* key) const;
    void push(Json value);                         // turns null into an array
    const std::vector<Json>& elements() const { return arr_; }
    std::vector<Json>& elements() { return arr_; }
    const std::vector<Member>& members() const { return obj_; }
    std::vector<Member>& members() { return obj_; }

    // Serializes (compact, or indented with `indent` spaces).
    std::string dump(int indent = 0) const;

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type type_ = Type::Null;
    double num_ = 0.0;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<Member> obj_;
};

struct Json::Member {
    std::string key;
    Json value;
};

// Base64 (RFC 4648) decoding, used for glTF data URIs. Returns false on invalid input.
bool base64Decode(const char* text, size_t length, std::vector<unsigned char>& out);

}  // namespace three
