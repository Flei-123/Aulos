// SPDX-License-Identifier: MPL-2.0
// The speech sounds of German and English and what each one sounds and looks
// like. Names are SAMPA.
#ifndef AUL_VOICE_PHONES_H
#define AUL_VOICE_PHONES_H

#include <string>

namespace aul::voice {

enum class PhoneKind { Silence, Vowel, Sonorant, Fricative, Stop, Aspirate };

struct Formants {
    float f1, f2, f3;
};

struct Phone {
    const char *name;
    PhoneKind kind;
    Formants from, to;          /* to differs for diphthongs               */
    float ms;                   /* stressed length                         */
    float voice;                /* voicing amplitude                       */
    float frication;            /* noise amplitude                         */
    float noiseHz, noiseWidth;  /* 0 width: flat noise, as for f and th    */
    float nasal;                /* 0..1 open velum                         */
    float mouth;                /* 0..1, for lips                          */
    /* shape of the tube: place of the narrowest point (0 glottis .. 1 lips),
     * its diameter in cm, and the lip opening in cm */
    float place, gap, lips;
};

/* NULL when the name is unknown. */
const Phone *findPhone(const std::string &name);
const Phone &silencePhone();

} // namespace aul::voice

#endif
