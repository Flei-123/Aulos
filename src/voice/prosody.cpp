// SPDX-License-Identifier: MPL-2.0
// Spoken melody and rhythm: stressed vowels are longer and higher, a phrase
// sinks towards its end, a question rises.
#include "segment.h"

#include "det_math.h"

namespace aul::voice {
namespace {

constexpr float kUnstressed = 0.72f, kConsonant = 0.9f, kFinalLengthening = 1.4f;
constexpr float kCommaMs = 180.0f, kStopMs = 360.0f;
/* semitones around the voice's pitch */
constexpr float kPhraseStart = 1.5f, kPhraseEnd = -2.0f, kAccent = 3.0f;
constexpr float kFall = -4.0f, kRise = 6.0f, kContinue = 1.5f;

struct Phrase {
    size_t first, last;     /* words, inclusive */
    char end;
};

std::vector<Phrase> phrases(const std::vector<Word> &words) {
    std::vector<Phrase> out;
    size_t first = 0;
    for (size_t i = 0; i < words.size(); ++i) {
        if (!words[i].end && i + 1 < words.size()) continue;
        out.push_back({first, i, words[i].end ? words[i].end : '.'});
        first = i + 1;
    }
    return out;
}

float hz(const Preset &p, float semitones) {
    return p.pitch * (float)det_semitones(semitones * p.range);
}

bool isVowel(const Phone &p) { return p.kind == PhoneKind::Vowel; }

void addWord(Utterance &u, const Preset &p, const Word &word, int index, float base, bool final) {
    const std::vector<Sound> sounds = soundsOf(word.phones);
    size_t lastVowel = 0;
    for (size_t i = 0; i < sounds.size(); ++i)
        if (isVowel(*sounds[i].phone)) lastVowel = i;
    for (size_t i = 0; i < sounds.size(); ++i) {
        const Phone &phone = *sounds[i].phone;
        float ms = phone.ms * kConsonant;
        if (isVowel(phone)) ms = phone.ms * (sounds[i].stressed ? 1.0f : kUnstressed);
        if (final && i >= lastVowel) ms *= kFinalLengthening;
        ms /= p.rate;
        const float at = totalMs(u.segments);
        if (isVowel(phone)) {
            const float lift = sounds[i].stressed ? kAccent : 0.0f;
            u.pitch.push_back({at + ms * 0.4f, hz(p, base + lift)});
        }
        addPhone(u.segments, phone, ms, index);
    }
}

void addPhrase(Utterance &u, const Preset &p, const std::vector<Word> &words, const Phrase &phrase) {
    u.pitch.push_back({totalMs(u.segments), hz(p, kPhraseStart)});
    const float count = (float)(phrase.last - phrase.first + 1);
    float base = kPhraseStart;
    for (size_t w = phrase.first; w <= phrase.last; ++w) {
        base = kPhraseStart + (kPhraseEnd - kPhraseStart) * (float)(w - phrase.first) / count;
        addWord(u, p, words[w], (int)w, base, w == phrase.last);
    }
    const float tail = phrase.end == '?' ? kRise : phrase.end == ',' ? kContinue : kFall;
    u.pitch.push_back({totalMs(u.segments), hz(p, base + tail)});
    addPhone(u.segments, silencePhone(), (phrase.end == ',' ? kCommaMs : kStopMs) / p.rate, -1);
}

} // namespace

Utterance speechUtterance(const std::vector<Word> &words, const Preset &preset) {
    Utterance u;
    for (const Word &w : words) u.words.push_back(w.text);
    for (const Phrase &phrase : phrases(words)) addPhrase(u, preset, words, phrase);
    return u;
}

} // namespace aul::voice
