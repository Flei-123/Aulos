// SPDX-License-Identifier: MPL-2.0
// Text to sounds, singing on the beat, the voice files and the golden
// checksums that pin the output to the bit on every platform.
#include "aulos_voice.h"
#include "event_fixture.h"

#include "voice/sing.h"
#include "voice/text/text.h"

#include "core/json.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

using fixture::Score;
using namespace aul::voice;

namespace {

aul_speech speak(const std::string &request, Score &s) {
    aul_speech speech = {};
    char error[256] = {0};
    if (aul_speak(request.c_str(), &speech, error, sizeof(error)) != AUL_OK)
        s.check("the request is spoken", false, error);
    return speech;
}

/* FNV-1a over the 16 bit samples */
uint64_t checksum(const aul_speech &speech) {
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i = 0; i < speech.frames; ++i) {
        const uint16_t v = (uint16_t)(int16_t)std::lround(speech.samples[i] * 32767.0f);
        h = (h ^ (v & 0xFF)) * 1099511628211ull;
        h = (h ^ (v >> 8)) * 1099511628211ull;
    }
    return h;
}

void text(Score &s) {
    const struct { const char *word, *phones; } german[] = {
        {"schule", "S 'u: l @"}, {"ich", "'I C"},       {"nacht", "n 'a x t"}, {"wasser", "v 'a s 6"},
        {"spielen", "S p 'i: l @ n"}, {"verstehen", "f E 6 S t 'e: @ n"}, {"tag", "t 'a: k"}};
    for (const auto &w : german) s.check(w.word, germanPhones(w.word) == w.phones, germanPhones(w.word));
    s.check("english comes from the dictionary", englishPhones("daisy") == "d 'eI z i:", englishPhones("daisy"));
    s.check("unknown english words follow the rules", !englishPhones("blorptastic").empty());
    s.check("numbers in German", numberWords(1921, Language::German) == "eintausendneunhunderteinundzwanzig",
            numberWords(1921, Language::German));
    s.check("numbers in English", numberWords(-305, Language::English) == "minus three hundred five");
    const std::vector<Word> words = splitWords("Dr. Z kommt um 8, z.B. heute?", Language::German);
    std::string joined;
    for (const Word &w : words) joined += w.text + (w.end ? std::string(1, w.end) : "") + " ";
    s.check("abbreviations, numbers, punctuation", joined == "doktor z kommt um acht, zum beispiel heute? ", joined);
}

void singing(Score &s) {
    s.check("A4 is 440 Hz", std::fabs(noteHz("A4") - 440.0f) < 0.01f);
    s.check("C#5 and Db5 are one key", noteHz("C#5") == noteHz("Db5"));
    aul_speech song = speak(R"({"sing":{"tempo":60,"notes":[["A4",1,"/l a:"],["B4",1,"/s a:"]]}})", s);
    if (!song.frames) return;
    /* the vowels begin on the beats, one second apart */
    float starts[2] = {0, 0};
    int found = 0;
    for (uint32_t i = 0; i < song.phone_count && found < 2; ++i)
        if (!std::strcmp(song.phones[i].text, "A") || !std::strcmp(song.phones[i].text, "a:") ||
            !std::strcmp(song.phones[i].text, "V"))
            starts[found++] = song.phones[i].start;
    s.check("vowels start one beat apart", found == 2 && std::fabs(starts[1] - starts[0] - 1.0f) < 0.02f,
            std::to_string(starts[1] - starts[0]));
    aul_speech_free(&song);
}

void outputs(Score &s) {
    aul_speech a = speak(R"({"lang":"de","text":"Hallo Welt."})", s);
    if (!a.frames) return;
    s.check("words with times", a.word_count == 2 && std::string(a.words[1].text) == "welt" &&
                                    a.words[1].start >= a.words[0].end - 0.001f);
    s.check("sounds with times", a.phone_count >= 6);
    float open = 0.0f;
    for (uint32_t i = 0; i < a.mouth_count; ++i) open = a.mouth[i] > open ? a.mouth[i] : open;
    s.check("the mouth opens and closes", open > 0.5f && a.mouth[a.mouth_count - 1] == 0.0f);
    aul_speech b = speak(R"({"lang":"de","text":"Hallo Welt."})", s);
    s.check("the same request gives the same samples", checksum(a) == checksum(b));
    aul_speech_free(&a);
    aul_speech_free(&b);
}

/* If a change to the synthesis is intended, listen to it and update these. */
void golden(Score &s) {
    const struct { const char *name, *request; uint64_t sum; } cases[] = {
        {"golden: formant", R"({"lang":"de","text":"Der Park ist geschlossen."})", 0x7000f6af8973df80ull},
        {"golden: tube, sung", R"({"voice":"1961","sing":{"tempo":120,"notes":[["D5",2,"Dai"],["B4",2,"sy"]]}})", 0xfae1c19222c58ddcull},
        {"golden: robot", R"({"voice":"robot","text":"Power is off."})", 0xa947a7b6c39877d3ull},
        {"golden: speaker", R"({"voice":"speaker","lang":"de","text":"Achtung, 3 Minuten."})", 0xd7f0943cc1322e96ull},
        {"golden: gibber", R"({"voice":"gibber","text":"hello little creature"})", 0x1beb6a9ef3d32997ull},
    };
    for (const auto &c : cases) {
        aul_speech speech = speak(c.request, s);
        const uint64_t sum = checksum(speech);
        char text[32];
        std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)sum);
        s.check(c.name, speech.frames > 0 && sum == c.sum, text);
        aul_speech_free(&speech);
    }
}

std::string compact(const std::string &json) {
    auljson::Value v;
    std::string error, out;
    if (!auljson::parse(json, v, error)) return error;
    for (const auto &m : v.object) {
        out += m.first + "=" + (m.second.type == auljson::Type::String ? m.second.string
                                                                       : std::to_string(m.second.numberOr(0.0)));
        out += ";";
    }
    return out;
}

void voices(Score &s) {
    for (const char *name : {"default", "1961", "robot", "speaker", "gibber"}) {
        std::ifstream in(std::string("voices/") + name + ".voice.json");
        std::stringstream file;
        file << in.rdbuf();
        const std::string line = R"({"text":"one two","voice":)";
        aul_speech a = speak(line + "\"" + name + "\"}", s), b = speak(line + file.str() + "}", s);
        s.check((std::string("voices/ file equals built in: ") + name).c_str(),
                a.frames && checksum(a) == checksum(b), compact(file.str()));
        aul_speech_free(&a);
        aul_speech_free(&b);
    }
}

void refused(Score &s) {
    for (const char *request : {R"({"txt":"x"})", R"({"text":"x","voice":"nobody"})",
                                R"({"text":"x","voice":{"pich":2}})", R"({"sing":{"notes":[["H4",1,"a"]]}})",
                                R"({"text":"...","lang":"de"})", R"({"text":"x","lang":"fr"})"}) {
        aul_speech speech = {};
        char error[256] = {0};
        const bool failed = aul_speak(request, &speech, error, sizeof(error)) != AUL_OK;
        s.check("a bad request is refused with a reason", failed && error[0] && !speech.samples, error);
    }
}

void played(Score &s) {
    aul_config config = {};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    aul_speech speech = speak(R"({"text":"one two"})", s);
    const aul_result added = aul_add_sound(sys, "line", speech.samples, speech.frames, speech.sample_rate, "sfx");
    s.check("a spoken line becomes an event", added == AUL_OK && aul_event_exists(sys, "line"),
            aul_last_error(sys));
    s.check("it starts", aul_play(sys, "line") != AUL_INVALID_INSTANCE, "");
    std::vector<float> stereo(speech.sample_rate * 2, 0.0f);
    aul_render(sys, stereo.data(), speech.sample_rate);
    float peak = 0.0f;
    for (float v : stereo) peak = std::max(peak, std::fabs(v));
    s.check("and is heard", peak > 0.05f, std::to_string(peak));
    aul_result last = AUL_OK;
    for (int i = 0; i < AUL_MAX_ADDED_SOUNDS && last == AUL_OK; ++i)
        last = aul_add_sound(sys, std::to_string(i).c_str(), speech.samples, 1, speech.sample_rate, nullptr);
    s.check("the table has a ceiling", last == AUL_ERR_OUT_OF_MEMORY, aul_last_error(sys));
    aul_speech_free(&speech);
    aul_destroy(sys);
}

} // namespace

int main() {
    Score score;
    text(score);
    singing(score);
    outputs(score);
    golden(score);
    voices(score);
    refused(score);
    played(score);
    return score.finish();
}
