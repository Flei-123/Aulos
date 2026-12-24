// SPDX-License-Identifier: MPL-2.0
// Writing JSON: reports and banks. Reading is core/json.h.
#ifndef AUL_STUDIO_JSON_OUT_H
#define AUL_STUDIO_JSON_OUT_H

#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace aul::studio {

inline std::string quote(const std::string &s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c == '\n') out += "\\n";
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    return out + "\"";
}

inline std::string number(double v) {
    if (!std::isfinite(v)) return "null";
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

inline auljson::Value jsonNumber(double v) {
    auljson::Value out;
    out.type = auljson::Type::Number;
    out.number = v;
    return out;
}
inline auljson::Value jsonString(const std::string &v) {
    auljson::Value out;
    out.type = auljson::Type::String;
    out.string = v;
    return out;
}

inline auljson::Value jsonBool(bool v) {
    auljson::Value out;
    out.type = auljson::Type::Bool;
    out.boolean = v;
    return out;
}

inline void setMember(auljson::Value &object, const std::string &key, const auljson::Value &value) {
    for (auto &member : object.object)
        if (member.first == key) { member.second = value; return; }
    object.object.push_back({key, value});
}

/* a parsed value back to text, used when a bank is rewritten */
inline std::string dump(const auljson::Value &v) {
    switch (v.type) {
        case auljson::Type::Null: return "null";
        case auljson::Type::Bool: return v.boolean ? "true" : "false";
        case auljson::Type::Number: return number(v.number);
        case auljson::Type::String: return quote(v.string);
        case auljson::Type::Array: {
            std::string out = "[";
            for (size_t i = 0; i < v.array.size(); ++i) out += (i ? "," : "") + dump(v.array[i]);
            return out + "]";
        }
        default: {
            std::string out = "{";
            for (size_t i = 0; i < v.object.size(); ++i)
                out += (i ? "," : "") + quote(v.object[i].first) + ":" + dump(v.object[i].second);
            return out + "}";
        }
    }
}

} // namespace aul::studio

#endif
