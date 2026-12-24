// SPDX-License-Identifier: MPL-2.0
// A sampled instrument described by a subset of SFZ.
//
// Opcodes: sample, default_path, key, lokey, hikey, pitch_keycenter, lovel,
// hivel, volume, pan, tune, transpose, offset, seq_length, seq_position,
// lorand, hirand, loop_mode, loop_start, loop_end, loop_crossfade (seconds),
// ampeg_attack, ampeg_hold, ampeg_decay, ampeg_sustain, ampeg_release.
#ifndef AUL_STUDIO_SAMPLER_H
#define AUL_STUDIO_SAMPLER_H

#include "studio/clip.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace aul::studio {

struct Region {
    std::string sample;
    int lokey = 0, hikey = 127, center = 60;
    int lovel = 0, hivel = 127;
    int seqLength = 1, seqPosition = 1;
    float lorand = 0.0f, hirand = 1.0f;
    float volume = 0.0f, pan = 0.0f, tune = 0.0f;
    bool loop = false;
    double loopStart = 0, loopEnd = 0; /* frames of the file */
    float loopCrossfade = 0.05f;
    double offset = 0;                 /* frames of the file */
    float attack = 0.001f, hold = 0.0f, decay = 0.0f, sustain = 100.0f, release = 0.15f;
};

struct Loaded {
    Clip clip;        /* at kRate */
    double rateScale; /* kRate / file rate: opcodes count frames of the file */
};

class SampledInstrument {
public:
    bool load(const std::string &sfzPath, std::string &error);
    /* parses the text only; used by load() and the tests */
    bool parse(const std::string &text, const std::string &baseDir, std::string &error);

    /* Adds one note at frame `start`. velocity 0..1; turn counts the notes so
     * that round robins rotate. */
    bool play(int midi, float velocity, float gateSeconds, uint32_t turn, uint32_t random, Clip &out,
              size_t start, float gain, std::string &error);

    const std::vector<Region> &regions() const { return regions_; }
    void keyRange(int &low, int &high) const;

private:
    const Region *pick(int midi, int velocity, uint32_t turn, float random) const;
    const Loaded *sample(const std::string &path, std::string &error);

    std::vector<Region> regions_;
    std::map<std::string, std::unique_ptr<Loaded>> cache_;
};

/* "c4" / "A#3" / "Bb2" / "60" -> MIDI number with c4 = 60, -1 if unreadable */
int noteNumber(const std::string &text);

/* Scans a downloaded recording folder, measures every recording and writes
 * <folder>/instruments/<name>.sfz plus <folder>/library.json. */
bool scanLibrary(const std::string &folder, std::string &report, std::string &error);

} // namespace aul::studio

#endif
