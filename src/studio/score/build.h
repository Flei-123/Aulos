// SPDX-License-Identifier: MPL-2.0
// Score text -> finished mix and one stem per track.
#ifndef AUL_STUDIO_SCORE_BUILD_H
#define AUL_STUDIO_SCORE_BUILD_H

#include <string>

namespace aul::studio {

struct MusicRequest {
    std::string score;      /* the text itself */
    std::string outWav;
    std::string stemsDir;   /* "" -> no stems */
    std::string libraryDir; /* recorded instruments, may be "" */
    std::string baseDir;    /* for patch: and file references */
    /* with a bank: also write an adaptive music set (game_set.h), `set` is its JSON */
    std::string bankPath, set;
};

bool buildMusic(const MusicRequest &request, std::string &report, std::string &error);

} // namespace aul::studio

#endif
