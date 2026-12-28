// SPDX-License-Identifier: MPL-2.0
// The control values of 5 ms of speech: what the text side writes and every
// sound generator reads. Formant synthesis uses the acoustic half, the tube
// model the articulatory half.
#ifndef AUL_VOICE_FRAME_H
#define AUL_VOICE_FRAME_H

namespace aul::voice {

constexpr int kRate = 48000;
constexpr int kFrameSamples = kRate / 200;   /* 5 ms */

struct Frame {
    float f0 = 100.0f;
    float voice = 0.0f, aspiration = 0.0f, frication = 0.0f;
    float f1 = 500.0f, f2 = 1500.0f, f3 = 2500.0f;
    float noiseHz = 4000.0f, noiseWidth = 1500.0f;
    float nasal = 0.0f;
    float place = 0.5f, gap = 1.2f, lips = 1.1f;
    float mouth = 0.0f;
};

} // namespace aul::voice

#endif
