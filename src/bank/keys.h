// SPDX-License-Identifier: MPL-2.0
// Unknown keys are errors: a misspelled one would silently change nothing.
#ifndef AUL_BANK_KEYS_H
#define AUL_BANK_KEYS_H

#include "core/json.h"

#include <cstring>
#include <initializer_list>
#include <string>

namespace aul {

inline bool checkKeys(const auljson::Value &object, std::initializer_list<const char *> allowed,
                      const std::string &context, std::string &error) {
    for (const auto &member : object.object) {
        bool known = false;
        for (const char *key : allowed) known = known || member.first == key;
        if (known) continue;
        error = context + ": unknown key \"" + member.first + "\"";
        return false;
    }
    return true;
}

} // namespace aul

#endif
