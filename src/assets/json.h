// TwoDS - minimal JSON DOM (spritesheets, configs). Load-time only.
#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace two {
namespace json {

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    const Value* get(const char* key) const {
        if (type != Object) return nullptr;
        for (auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    double number(const char* key, double def = 0) const {
        const Value* v = get(key);
        if (!v) return def;
        if (v->type == Number) return v->num;
        if (v->type == String) return std::atof(v->str.c_str());
        return def;
    }
    bool boolean(const char* key, bool def = false) const {
        const Value* v = get(key);
        return v && v->type == Bool ? v->b : def;
    }
    std::string string(const char* key, const std::string& def = std::string()) const {
        const Value* v = get(key);
        return v && v->type == String ? v->str : def;
    }
    bool isObject() const { return type == Object; }
    bool isArray() const { return type == Array; }
};

// Returns false (with a message) on a syntax error.
bool parse(const std::string& text, Value& out, std::string* error = nullptr);

}  // namespace json
}  // namespace two
