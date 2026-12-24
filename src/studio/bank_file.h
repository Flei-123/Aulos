// SPDX-License-Identifier: MPL-2.0
// Editing a project's bank.json: the one place that writes banks.
#ifndef AUL_STUDIO_BANK_FILE_H
#define AUL_STUDIO_BANK_FILE_H

#include "core/json.h"

#include <string>

namespace aul::studio {

/* Adds `entry` to the array `list` ("events" or "music") of the bank at
 * `path`, replacing the entry of the same "name". A missing bank is created
 * with the usual buses. */
bool putBankEntry(const std::string &path, const char *list, const auljson::Value &entry, std::string &error);

/* names of files, events and music sets: letters, digits, _ and - */
bool safeName(const std::string &name);

} // namespace aul::studio

#endif
