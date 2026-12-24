// SPDX-License-Identifier: MPL-2.0
#include "bank_file.h"

#include "studio/clip.h"
#include "studio/json_out.h"

#include <algorithm>
#include <cctype>

namespace aul::studio {
namespace {

const char *const kNewBank =
    "{\"buses\":[{\"name\":\"master\"},{\"name\":\"sfx\",\"parent\":\"master\"},"
    "{\"name\":\"music\",\"parent\":\"master\"},{\"name\":\"ui\",\"parent\":\"master\"}],\"events\":[]}";

} // namespace

bool putBankEntry(const std::string &path, const char *list, const auljson::Value &entry, std::string &error) {
    auljson::Value bank;
    std::string text = kNewBank;
    readText(path, text);
    if (!auljson::parse(text, bank, error) || !bank.isObject()) {
        error = path + " is not a bank: " + error;
        return false;
    }
    auljson::Value entries;
    entries.type = auljson::Type::Array;
    const std::string name = entry.memberString("name", "");
    if (const auljson::Value *old = bank.find(list))
        for (const auljson::Value &e : old->array)
            if (e.memberString("name", "") != name) entries.array.push_back(e);
    entries.array.push_back(entry);
    setMember(bank, list, entries);
    if (writeText(path, dump(bank) + "\n")) return true;
    error = "cannot write " + path;
    return false;
}

bool safeName(const std::string &name) {
    return !name.empty() && name.size() < 80 &&
           std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
}

} // namespace aul::studio
