// A small JSON reader for the engine's lines (tools/engine/o2n_engine.py).
// Objects keep their keys in order; lookups are linear (the engine's
// objects are small).
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace o2n::gui::json
{
struct Value
{
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o;

    // A missing key or index gives a null value.
    const Value& operator[](const std::string& key) const;
    const Value& operator[](size_t index) const;
    bool has(const std::string& key) const;

    bool isNull() const { return type == Type::Null; }
    // The string, or `def` for any other type.
    std::string str(const std::string& def = "") const;
    // The number, or `def` for any other type.
    double num(double def = 0) const;
    // true, a non-zero number or a non-empty string.
    bool truthy() const;
    // Items of an array, members of an object, 0 otherwise.
    size_t size() const;
};

// false (and the reason in `error`) for text that is not one JSON value.
bool parse(const std::string& text, Value& out, std::string* error = nullptr);
}
