// SPDX-License-Identifier: MPL-2.0
// Tonal balance of real recordings, measured with this library's own meter.
// How the numbers were obtained: docs/STUDIO.md, section "Reference balance".
#ifndef AUL_STUDIO_REFERENCE_H
#define AUL_STUDIO_REFERENCE_H

#include <string>
#include <vector>

namespace aul::studio {

struct Profile {
    std::string name, source;
    double medianDb[7]; /* energy share per band, sub .. air */
    double lowDb[7];    /* second lowest and second highest excerpt: what a */
    double highDb[7];   /* real recording still does */
};

const Profile *findProfile(const std::string &name); /* null for "none" */
std::vector<std::string> profileNames();

} // namespace aul::studio

#endif
