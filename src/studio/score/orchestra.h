// SPDX-License-Identifier: MPL-2.0
// Instrument names of a score -> something that can play a note.
#ifndef AUL_STUDIO_SCORE_ORCHESTRA_H
#define AUL_STUDIO_SCORE_ORCHESTRA_H

#include "core/json.h"
#include "studio/sampler/sampler.h"
#include "studio/synth/patch.h"

#include <map>
#include <memory>
#include <string>

namespace aul::studio {

struct Player {
    SampledInstrument *sampled = nullptr; /* one of the two is set */
    const Patch *patch = nullptr;
    bool ring = false;  /* plays to the end of the recording */
    float pan = 0.0f, lowcut = 0.0f, lead = 0.0f;
};

class Orchestra {
public:
    /* libraryDir may hold no library: then only synth instruments exist */
    bool open(const std::string &libraryDir, std::string &error);

    /* "violins", "synth:braam", "patch:my.json" (relative to baseDir) */
    bool instrument(const std::string &name, const std::string &art, const std::string &baseDir,
                    Player &out, std::string &error);
    /* a drum name of a pattern line: the recorded kit first, else the synth one */
    bool drum(const std::string &name, const std::string &baseDir, Player &out, std::string &error);

    std::string describe() const; /* JSON list of everything that can play */

private:
    SampledInstrument *sampled(const std::string &file, std::string &error);
    bool patch(const std::string &key, const std::string &json, const std::string &baseDir, Player &out,
               std::string &error);

    std::string dir_;
    auljson::Value manifest_;
    std::map<std::string, std::unique_ptr<SampledInstrument>> sampled_;
    std::map<std::string, std::unique_ptr<Patch>> patches_;
};

} // namespace aul::studio

#endif
