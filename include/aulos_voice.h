/*
 * Aulos voice: speech and song synthesised at run time, without network, GPU or
 * data files. The same request gives the same samples on every platform.
 *
 *   {"text": "Hallo Welt.", "lang": "de", "voice": "1961"}
 *   {"sing": {"tempo": 90, "notes": [["D5", 3, "Dai"], ["B4", 3, "sy"]]},
 *    "lang": "en", "voice": "1961"}
 *
 * "lang" is "de" or "en" (default). "voice" is "default", "1961", "robot",
 * "speaker", "gibber" or an object like the files in voices/. Notes are
 * [pitch, beats, syllable]; "r" is a rest; a syllable "/..." gives SAMPA sounds
 * directly. Unknown keys are errors.
 *
 * Pure functions: safe from any thread, no aul_system needed. Play the result
 * with aul_add_sound + aul_play.
 *
 * License: MPL-2.0; the English dictionary is CMUdict (LICENSES/CMUdict.txt).
 */
#ifndef AULOS_VOICE_H
#define AULOS_VOICE_H

#include "aulos.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct aul_speech_mark {
    float start, end;       /* seconds                       */
    char  text[24];         /* a word, or a sound in SAMPA   */
} aul_speech_mark;

typedef struct aul_speech {
    float    *samples;      /* mono                          */
    uint32_t  frames, sample_rate;
    aul_speech_mark *phones;
    uint32_t  phone_count;
    aul_speech_mark *words; /* for subtitles                 */
    uint32_t  word_count;
    float    *mouth;        /* opening 0..1, for lips        */
    uint32_t  mouth_count, mouth_rate;   /* values per second */
} aul_speech;

/* On failure *out is empty and error says why. */
AUL_API aul_result aul_speak(const char *request_json, aul_speech *out, char *error, size_t error_len);
AUL_API void       aul_speech_free(aul_speech *speech);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* AULOS_VOICE_H */
