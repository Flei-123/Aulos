// SPDX-License-Identifier: MPL-2.0
#include "reference.h"

namespace aul::studio {
namespace {

/* 16 excerpts of 8 works, 60 s each: Brahms symphonies 1, 3, 4, Borodin
 * Steppes, Mendelssohn Scottish, Mozart 40, Tchaikovsky 6, Grieg Peer Gynt */
const std::vector<Profile> kProfiles = {
    {"orchestral",
     "public domain orchestra recordings (Musopen, archive.org/details/MusopenCollectionAsFlac)",
     {-15.9, -5.5, -6.0, -4.3, -13.6, -25.9, -43.6},
     {-31.8, -8.4, -7.4, -5.8, -18.3, -31.4, -50.1},
     {-12.2, -3.9, -4.5, -2.6, -11.5, -19.4, -33.4}},
};

} // namespace

const Profile *findProfile(const std::string &name) {
    for (const Profile &p : kProfiles)
        if (p.name == name) return &p;
    return nullptr;
}

std::vector<std::string> profileNames() {
    std::vector<std::string> out;
    for (const Profile &p : kProfiles) out.push_back(p.name);
    return out;
}

} // namespace aul::studio
