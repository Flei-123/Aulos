// SPDX-License-Identifier: MPL-2.0
// The one synthesis core: a patch is a stack of layers. Music instruments play
// a patch at the note's pitch, sound recipes place layers on a timeline.
#ifndef AUL_STUDIO_SYNTH_PATCH_H
#define AUL_STUDIO_SYNTH_PATCH_H

#include "core/biquad.h"
#include "core/json.h"
#include "studio/clip.h"

#include <string>
#include <vector>

namespace aul::studio {

/* A value over time: 440, [[0,200],[1.5,2000]] in seconds, or
 * {"rel":[[0,200],[1,2000]]} relative to the layer's length. */
struct Curve {
    std::vector<std::pair<float, float>> points;
    bool relative = false;

    Curve() = default;
    explicit Curve(float constant) : points{{0.0f, constant}} {}
    float at(float seconds, float length) const;
};

enum class Source { Sine, Triangle, Saw, Square, White, Pink, Brown, Fm, Resonator, Sample };

struct Mode { float ratio, decay, gain; };

struct Layer {
    Source source = Source::Sine;
    Curve freq{1.0f};          /* note patches: ratio to the note; recipes: Hz */
    Curve amp{1.0f};
    Curve pan{0.0f};
    Curve cutoff{20000.0f};
    Curve fmIndex{1.0f};
    FilterType filter = FilterType::LowPass;
    bool filtered = false;
    float q = 0.707f;
    float keytrack = 0.0f;     /* cutoff follows the note */
    float filterEnv = 0.0f;    /* octaves added at the envelope peak */
    float filterAttack = 0.01f, filterDecay = 0.3f;
    float lfoRate = 0.0f, lfoDepth = 0.0f; /* octaves on the cutoff */
    float vibratoRate = 0.0f, vibratoCents = 0.0f, vibratoDelay = 0.3f;
    float attack = 0.005f, decay = 0.1f, sustain = 1.0f, release = 0.05f;
    float gain = 0.0f;         /* dB */
    float drive = 0.0f;        /* dB of tanh */
    float semitones = 0.0f;
    float detune = 0.0f;       /* cents between unison voices */
    float width = 0.0f;        /* stereo spread of the unison voices */
    int   voices = 1;
    float fmRatio = 1.0f;
    float gateRate = 0.0f;     /* rhythmic chopping, pulses per second */
    float gateDuty = 0.5f;
    float at = 0.0f;           /* start offset in seconds */
    float length = 0.0f;       /* 0 -> as long as the note / recipe */
    std::vector<Mode> modes;   /* resonator partials, ratio to freq */
    float excite = 0.002f;     /* seconds of noise hitting the resonator */
    Clip  sample;              /* Source::Sample */
    float sampleStart = 0.0f;  /* seconds into the file where playing begins */
};

struct Patch {
    std::vector<Layer> layers;
    float gain = 0.0f;   /* dB */
    float release = 0.0f;
};

/* {"layers":[{...}],"gain":0}; sample paths are relative to baseDir */
bool parsePatch(const auljson::Value &spec, const std::string &baseDir, Patch &out, std::string &error);

/* Adds one note (or one recipe) to out starting at frame `start`. note_hz 0
 * means the layers' freq curves are absolute. */
void renderPatch(const Patch &patch, float noteHz, float gateSeconds, float velocity, uint32_t seed,
                 Clip &out, size_t start);

/* built in instruments and drums; null when unknown */
const char *presetJson(const std::string &name);
std::vector<std::string> presetNames();

} // namespace aul::studio

#endif
