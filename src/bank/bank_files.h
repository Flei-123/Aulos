// SPDX-License-Identifier: MPL-2.0
// Audio files a bank refers to, shared by events and music.
#ifndef AUL_BANK_FILES_H
#define AUL_BANK_FILES_H

#include <string>

struct aul_system;

namespace aul {

/* decodes once per path into memory; -1 with lastError set */
int loadSample(aul_system *sys, const std::string &relativePath);
/* checks that it decodes and remembers where to stream from; -1 with lastError set */
int loadStreamSource(aul_system *sys, const std::string &relativePath);

} // namespace aul

#endif
