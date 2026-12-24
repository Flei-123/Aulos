// SPDX-License-Identifier: MPL-2.0
// sound.check: the ears of an AI that cannot hear.
#ifndef AUL_STUDIO_CHECK_H
#define AUL_STUDIO_CHECK_H

#include <string>

namespace aul::studio {

struct CheckRequest {
    std::string file;
    std::string score;    /* score text, optional: tempo and wrong notes */
    std::string stemsDir; /* optional: per instrument pitch check */
    std::string picture;  /* PNG to write, optional */
    std::string profile = "orchestral";
};

bool checkSound(const CheckRequest &request, std::string &report, std::string &error);

} // namespace aul::studio

#endif
