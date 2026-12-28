// SPDX-License-Identifier: MPL-2.0
// The vowel begins on the beat: consonants in front of it are taken out of the
// note before, and the vowel fills the note up to its closing consonants.
#include "sing.h"

#include "core/json.h"
#include "det_math.h"

#include <algorithm>
#include <cstring>

namespace aul::voice {
namespace {

constexpr float kGlideMs = 60.0f;      /* from one note to the next       */
constexpr float kConsonantMs = 0.9f;   /* share of the spoken length      */
constexpr float kShortestVowelMs = 60.0f;

struct Syllable {
    std::vector<Sound> onset, coda;
    const Phone *vowel = nullptr;
};

struct Note {
    float hz = 0.0f;       /* 0: rest */
    float ms = 0.0f;
    Syllable syllable;
};

Syllable split(const std::vector<Sound> &sounds) {
    Syllable s;
    for (const Sound &sound : sounds) {
        const bool vowel = sound.phone->kind == PhoneKind::Vowel;
        if (vowel && !s.vowel) s.vowel = sound.phone;
        else (s.vowel ? s.coda : s.onset).push_back(sound);
    }
    return s;
}

float consonantsMs(const std::vector<Sound> &sounds) {
    float total = 0.0f;
    for (const Sound &s : sounds) total += s.phone->ms * kConsonantMs;
    return total;
}

bool readNote(const auljson::Value &item, Language language, float beatMs, Note &note, std::string &error) {
    if (!item.isArray() || item.array.size() < 2) {
        error = "a note is [pitch, beats, syllable]";
        return false;
    }
    const std::string pitch = item.array[0].string;
    note.ms = (float)item.array[1].numberOr(0.0) * beatMs;
    note.hz = pitch == "r" ? 0.0f : noteHz(pitch);
    if (note.ms <= 0.0f || (pitch != "r" && note.hz <= 0.0f)) {
        error = "bad note \"" + pitch + "\"";
        return false;
    }
    if (pitch == "r") return true;
    const std::string text = item.array.size() > 2 ? item.array[2].string : "";
    std::string phones;
    if (!text.empty() && text[0] == '/') phones = text.substr(1);
    else
        for (const Word &w : analyse(text, language)) phones += (phones.empty() ? "" : " ") + w.phones;
    note.syllable = split(soundsOf(phones));
    if (!note.syllable.vowel) note.syllable.vowel = findPhone("a:"); /* a bare note is sung on "a" */
    return true;
}

void addConsonants(Utterance &u, const std::vector<Sound> &sounds, int word) {
    for (const Sound &s : sounds) addPhone(u.segments, *s.phone, s.phone->ms * kConsonantMs, word);
}

/* Fills the time up to `end` (ms) with the vowel and coda, keeping room for
 * the consonants that lead into the next note. */
void addNote(Utterance &u, const Note &note, float start, float end) {
    const int word = (int)u.words.size();
    if (note.hz <= 0.0f) {
        if (end > start) addPhone(u.segments, silencePhone(), end - start, -1);
        return;
    }
    const float vowel = std::max(kShortestVowelMs, end - start - consonantsMs(note.syllable.coda));
    const float previous = u.pitch.empty() ? note.hz : u.pitch.back().hz;
    u.pitch.push_back({start, previous});
    u.pitch.push_back({start + kGlideMs, note.hz});
    u.pitch.push_back({end, note.hz});
    addPhone(u.segments, *note.syllable.vowel, vowel, word);
    addConsonants(u, note.syllable.coda, word);
}

std::string textOf(const auljson::Value &item) {
    return item.array.size() > 2 ? item.array[2].string : std::string();
}

} // namespace

float noteHz(const std::string &note) {
    if (note.size() < 2 || note[0] < 'A' || note[0] > 'G') return 0.0f;
    const int semitone[] = {9, 11, 0, 2, 4, 5, 7};     /* A B C D E F G */
    int key = semitone[note[0] - 'A'];
    size_t i = 1;
    if (note[i] == '#') ++key, ++i;
    else if (note[i] == 'b') --key, ++i;
    if (i + 1 != note.size() || note[i] < '0' || note[i] > '8') return 0.0f;
    const int midi = 12 * (note[i] - '0' + 1) + key;
    return (float)(440.0 * det_semitones(midi - 69));
}

bool songUtterance(const auljson::Value &spec, Language language, const Preset &preset, Utterance &out,
                   std::string &error) {
    const float tempo = (float)spec.memberNumber("tempo", 90.0);
    const auljson::Value *list = spec.find("notes");
    if (!list || !list->isArray() || list->array.empty() || tempo < 20.0f || tempo > 400.0f) {
        error = "sing needs a tempo of 20..400 and notes";
        return false;
    }
    std::vector<Note> notes(list->array.size());
    for (size_t i = 0; i < notes.size(); ++i)
        if (!readNote(list->array[i], language, 60000.0f / tempo / preset.rate, notes[i], error)) return false;

    out.sung = true;
    /* the first note's consonants need somewhere to be */
    float beat = consonantsMs(notes[0].syllable.onset) + 100.0f;
    addPhone(out.segments, silencePhone(), 100.0f, -1);
    for (size_t i = 0; i < notes.size(); ++i) {
        const Syllable &s = notes[i].syllable;
        addConsonants(out, s.onset, (int)out.words.size());
        beat += notes[i].ms;
        const float lead = i + 1 < notes.size() ? consonantsMs(notes[i + 1].syllable.onset) : 0.0f;
        addNote(out, notes[i], totalMs(out.segments), beat - lead);
        if (notes[i].hz > 0.0f) out.words.push_back(textOf(list->array[i]));
    }
    addPhone(out.segments, silencePhone(), 300.0f, -1);
    return true;
}

} // namespace aul::voice
