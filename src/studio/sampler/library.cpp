// SPDX-License-Identifier: MPL-2.0
// Turns the downloaded recording folders into tuned, level matched SFZ
// instruments. File names alone cannot be trusted (some call middle C "C3"),
// so every pitch and level is measured.
#include "sampler.h"

#include "core/files.h"
#include "studio/check/pitch.h"
#include "studio/json_out.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace aul::studio {
namespace {

struct ArtSpec {
    const char *instrument, *art, *folder, *prefix; /* prefix filters file names */
    int flags;
};
enum { kSustain = 1, kRing = 2, kUnpitched = 4 };

const ArtSpec kArts[] = {
    {"violins", "sustain", "Strings/Violin_Section/susVib", "", kSustain},
    {"violins", "spic", "Strings/Violin_Section/Spic", "", 0},
    {"violins", "trem", "Strings/Violin_Section/Trem", "", kSustain},
    {"violins", "pizz", "Strings/Violin_Section/Pizz", "", kRing},
    {"violas", "sustain", "Strings/Viola_Section/susvib", "", kSustain},
    {"violas", "spic", "Strings/Viola_Section/spic", "", 0},
    {"violas", "trem", "Strings/Viola_Section/trem", "", kSustain},
    {"violas", "pizz", "Strings/Viola_Section/pizz", "", kRing},
    {"cellos", "sustain", "Strings/Cello_Section/susvib", "", kSustain},
    {"cellos", "spic", "Strings/Cello_Section/spic", "", 0},
    {"cellos", "trem", "Strings/Cello_Section/trem", "", kSustain},
    {"cellos", "pizz", "Strings/Cello_Section/pizzT", "", kRing},
    {"basses", "sustain", "Strings/Solo_Contrabass/SusVib", "", kSustain},
    {"basses", "spic", "Strings/Solo_Contrabass/Spic", "", 0},
    {"basses", "trem", "Strings/Solo_Contrabass/Trem", "", kSustain},
    {"basses", "pizz", "Strings/Solo_Contrabass/Pizz", "", kRing},
    {"solo_violin", "sustain", "Strings/Solo_Violin/Arco_Vib", "", kSustain},
    {"solo_violin", "spic", "Strings/Solo_Violin/spic", "", 0},
    {"harp", "sustain", "Strings/Harp", "", kRing},
    {"horns", "sustain", "Brass/F_Horn/sus", "", kSustain},
    {"horns", "stac", "Brass/F_Horn/stac", "", 0},
    {"trombones", "sustain", "Brass/Tenor_Trombone/sus", "", kSustain},
    {"trombones", "stac", "Brass/Tenor_Trombone/stac", "", 0},
    {"tuba", "sustain", "Brass/Tuba/sus", "", kSustain},
    {"tuba", "stac", "Brass/Tuba/stac", "", 0},
    {"trumpets", "sustain", "Brass/Trumpet/sus", "", kSustain},
    {"trumpets", "stac", "Brass/Trumpet/stac", "", 0},
    {"flute", "sustain", "Woodwinds/Flute/susvib", "", kSustain},
    {"flute", "stac", "Woodwinds/Flute/stac", "", 0},
    {"oboe", "sustain", "Woodwinds/Oboe/Sus", "", kSustain},
    {"oboe", "stac", "Woodwinds/Oboe/Stacc", "", 0},
    {"clarinet", "sustain", "Woodwinds/Clarinet/susLong", "", kSustain},
    {"clarinet", "stac", "Woodwinds/Clarinet/stac", "", 0},
    {"bassoon", "sustain", "Woodwinds/Bassoon/sus", "", kSustain},
    {"bassoon", "stac", "Woodwinds/Bassoon/stac", "", 0},
    {"piccolo", "sustain", "Woodwinds/Piccolo/Sus", "", kSustain},
    {"piccolo", "stac", "Woodwinds/Piccolo/Stac", "", 0},
    {"glockenspiel", "sustain", "Percussion/Glock", "", kRing},
    {"piano", "sustain", "Keys/Upright_Nr1", "", kRing},
    {"organ_pipes", "sustain", "Keys/Organ/Quiet", "NT5_Man3", kSustain},
    {"timpani", "sustain", "Percussion/Timpani", "Timpani", kRing},
    {"kick", "drum", "Percussion", "BDrumNewhit", kRing | kUnpitched},
    {"snare", "drum", "Percussion", "Snare2-HitSN", kRing | kUnpitched},
    {"crash", "drum", "Percussion", "cymbal-crash1", kRing | kUnpitched},
    {"swell", "drum", "Percussion", "susCymb1-cresc-Median", kRing | kUnpitched},
    {"gong", "drum", "Percussion", "gongHit", kRing | kUnpitched},
    {"anvil", "drum", "Percussion", "Anvil_Hit1", kRing | kUnpitched},
    {"cymbal", "drum", "Percussion", "susCymb1-hit_", kRing | kUnpitched},
};

struct Seat { const char *instrument; int octave; float pan, lowcut, lead; };
/* where each section sits and how early a long note must start to speak */
const Seat kSeats[] = {
    {"violins", 5, -0.45f, 170, 0.055f}, {"violas", 4, 0.12f, 120, 0.055f},
    {"cellos", 3, 0.40f, 60, 0.055f},    {"basses", 2, 0.55f, 32, 0.055f},
    {"solo_violin", 5, -0.2f, 180, 0.04f}, {"harp", 4, -0.6f, 80, 0},
    {"horns", 3, -0.30f, 80, 0.035f},    {"trombones", 3, 0.35f, 60, 0.035f},
    {"tuba", 2, 0.30f, 32, 0.035f},      {"trumpets", 4, 0.12f, 150, 0.03f},
    {"flute", 5, -0.12f, 200, 0.03f},    {"oboe", 5, 0.08f, 180, 0.03f},
    {"clarinet", 4, -0.08f, 120, 0.03f}, {"bassoon", 2, 0.18f, 50, 0.03f},
    {"piccolo", 6, -0.12f, 300, 0.03f},  {"glockenspiel", 5, -0.35f, 250, 0},
    {"piano", 4, -0.25f, 40, 0},         {"organ_pipes", 4, 0, 60, 0.03f},
    {"timpani", 2, -0.15f, 40, 0},
};

struct Recording {
    std::string path; /* relative to the library */
    int named = -1;   /* MIDI from the file name */
    int layer = 0;
    float measured = -1.0f, rmsDb = -20.0f, peakDb = 0.0f;
    size_t onset = 0, frames = 0; /* at kRate */
    double fileScale = 1.0;       /* file frames per kRate frame */
};

int dynamicRank(const std::string &word) {
    static const char *const kWords[] = {"pp", "p", "mp", "mf", "f", "ff", "fff"};
    for (int i = 0; i < 7; ++i)
        if (word == kWords[i]) return i + 1;
    return -1;
}

void parseName(const std::string &stem, Recording &r) {
    size_t from = 0;
    while (from <= stem.size()) {
        size_t to = stem.find('_', from);
        if (to == std::string::npos) to = stem.size();
        const std::string part = stem.substr(from, to - from);
        from = to + 1;
        if (part.size() >= 2 && part.size() <= 4 && std::isupper((unsigned char)part[0]) &&
            noteNumber(part) >= 0) r.named = noteNumber(part);
        else if (part.size() >= 2 && part[0] == 'v' && std::isdigit((unsigned char)part[1]))
            r.layer = std::atoi(part.c_str() + 1);
        else if (dynamicRank(part) > 0) r.layer = dynamicRank(part);
    }
}

bool measure(const std::string &folder, int flags, Recording &r) {
    std::vector<uint8_t> bytes;
    const std::string full = folder + "/" + r.path;
    Clip clip;
    if (!FileSource().readAll(full, bytes) || !readClip(full, clip)) return false;
    r.fileScale = (double)sourceRate(bytes) / (double)kRate;
    r.frames = clip.frames();
    const float peak = clip.peak();
    if (peak <= 0) return false;
    r.peakDb = gainToDb(peak);
    while (r.onset < r.frames && std::fabs(clip.data[r.onset * 2]) < peak * 0.02f &&
           std::fabs(clip.data[r.onset * 2 + 1]) < peak * 0.02f) ++r.onset;
    const size_t span = std::min(r.frames - r.onset, (size_t)((flags & kSustain) ? kRate * 2 : kRate / 2));
    double power = 0;
    for (size_t i = r.onset; i < r.onset + span; ++i)
        power += 0.5 * ((double)clip.data[i * 2] * clip.data[i * 2] +
                        (double)clip.data[i * 2 + 1] * clip.data[i * 2 + 1]);
    r.rmsDb = gainToDb((float)std::sqrt(power / (double)std::max<size_t>(span, 1)));
    if (flags & kUnpitched) return true;
    const size_t settle = (flags & kSustain) ? kRate / 2 : kRate / 25;
    const Pitch p = detectPitch(clip, std::min(r.onset + settle, r.frames / 2));
    if (p.hz > 0 && p.confidence > 0.5f) r.measured = midiFromHz(p.hz);
    return true;
}

std::vector<Recording> collect(const std::string &folder, const ArtSpec &spec) {
    std::vector<Recording> out;
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(folder + "/" + spec.folder, error)) {
        const std::string name = entry.path().filename().string();
        if (!entry.is_regular_file() || entry.path().extension() != ".wav") continue;
        if (name.rfind(spec.prefix, 0) != 0) continue;
        Recording r;
        r.path = std::string(spec.folder) + "/" + name;
        parseName(entry.path().stem().string(), r);
        if (measure(folder, spec.flags, r)) out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const Recording &a, const Recording &b) { return a.path < b.path; });
    return out;
}

/* The octave the file names are off by, agreed on by the whole folder. */
int octaveShift(const std::vector<Recording> &list) {
    std::vector<int> shifts;
    for (const Recording &r : list)
        if (r.named >= 0 && r.measured >= 0)
            shifts.push_back((int)std::lround((r.measured - r.named) / 12.0f) * 12);
    if (shifts.empty()) return 0;
    std::sort(shifts.begin(), shifts.end());
    return shifts[shifts.size() / 2];
}

/* key centre of a recording and how many cents it is off */
void tuneOf(const Recording &r, int shift, int &center, float &cents) {
    cents = 0;
    if (r.named < 0) { /* timpani: the name says nothing, the ear decides */
        center = r.measured >= 0 ? (int)std::lround(r.measured) : 45;
        if (r.measured >= 0) cents = ((float)center - r.measured) * 100.0f;
        return;
    }
    center = r.named + shift;
    if (r.measured < 0) return;
    float off = std::fmod(r.measured - (float)center, 12.0f); /* octave slips of the detector */
    if (off > 6) off -= 12;
    if (off < -6) off += 12;
    if (std::fabs(off) < 0.6f) cents = -off * 100.0f;
}

std::string regionLines(const Recording &r, const ArtSpec &spec, int center, float cents, int step,
                        int steps) {
    const bool drum = spec.flags & kUnpitched;
    /* softer layers stay a little quieter: 3 dB per step (drums 5) */
    const float below = (float)(steps - 1 - step) * (drum ? 5.0f : 3.0f);
    const float volume = clampf((drum ? -6.0f - r.peakDb : -20.0f - r.rmsDb) - below, -30.0f, 30.0f);
    const double offset = (double)(r.onset > 96 ? r.onset - 96 : 0) * r.fileScale;
    std::string line = "<region> sample=../" + r.path + " pitch_keycenter=" + std::to_string(center) +
                       " volume=" + number(volume) + " tune=" + number(cents) +
                       " offset=" + std::to_string((long)offset);
    const size_t body = r.frames - r.onset;
    if ((spec.flags & kSustain) && body > kRate * 3 / 2) {
        const double from = (double)r.onset + 0.3 * (double)body;
        const double to = (double)r.frames - std::max(0.4 * kRate, 0.2 * (double)body);
        line += " loop_mode=loop_continuous loop_start=" + std::to_string((long)(from * r.fileScale)) +
                " loop_end=" + std::to_string((long)(to * r.fileScale)) +
                " loop_crossfade=" + number(std::min(0.35, (to - from) / kRate / 2));
    }
    const float release = (spec.flags & kSustain) ? 0.35f : (drum ? 1.0f : 0.25f);
    return line + " ampeg_release=" + number(release);
}

/* lokey/hikey split halfway between neighbouring recordings; velocity layers
 * share the range evenly; repeated takes become a round robin */
std::string instrumentText(const std::vector<Recording> &list, const ArtSpec &spec) {
    const bool drum = spec.flags & kUnpitched;
    const int shift = octaveShift(list);
    std::map<int, std::map<int, std::vector<std::pair<const Recording *, float>>>> keys;
    for (const Recording &r : list) {
        int center = 60;
        float cents = 0;
        if (!drum) tuneOf(r, shift, center, cents);
        keys[center][r.layer].push_back({&r, cents});
    }
    std::string out = "// generated by the Aulos library scan from VSCO 2 CE (CC0)\n";
    for (auto k = keys.begin(); k != keys.end(); ++k) {
        const int low = k == keys.begin() ? 0 : (std::prev(k)->first + k->first) / 2 + 1;
        const int high = std::next(k) == keys.end() ? 127 : (k->first + std::next(k)->first) / 2;
        int step = 0;
        const int steps = (int)k->second.size();
        for (const auto &layer : k->second) {
            out += "<group> lokey=" + std::to_string(low) + " hikey=" + std::to_string(high) +
                   " lovel=" + std::to_string(step * 128 / steps) +
                   " hivel=" + std::to_string((step + 1) * 128 / steps - 1) +
                   " seq_length=" + std::to_string(layer.second.size()) + "\n";
            for (size_t take = 0; take < layer.second.size(); ++take)
                out += regionLines(*layer.second[take].first, spec, k->first, layer.second[take].second,
                                   step, steps) + " seq_position=" + std::to_string(take + 1) + "\n";
            ++step;
        }
    }
    return out;
}

std::string artEntry(const ArtSpec &spec, const std::string &file) {
    return quote(spec.art) + ":{\"file\":" + quote(file) +
           ",\"ring\":" + ((spec.flags & kRing) ? "true" : "false") + "}";
}

std::string manifest(const std::map<std::string, std::string> &pitched, const std::string &drums) {
    std::string out = "{\n\"instruments\":{";
    bool first = true;
    for (const Seat &seat : kSeats) {
        auto it = pitched.find(seat.instrument);
        if (it == pitched.end()) continue;
        out += std::string(first ? "" : ",") + "\n" + quote(seat.instrument) +
               ":{\"oct\":" + std::to_string(seat.octave) + ",\"pan\":" + number(seat.pan) +
               ",\"lowcut\":" + number(seat.lowcut) + ",\"lead\":" + number(seat.lead) +
               ",\"arts\":{" + it->second + "}}";
        first = false;
    }
    return out + "},\n\"drums\":{" + drums + "}\n}\n";
}

} // namespace

bool scanLibrary(const std::string &folder, std::string &report, std::string &error) {
    if (!makeDirs(folder + "/instruments")) {
        error = "cannot write into " + folder;
        return false;
    }
    std::map<std::string, std::string> pitched;
    std::string drums, summary;
    size_t total = 0;
    for (const ArtSpec &spec : kArts) {
        const std::vector<Recording> list = collect(folder, spec);
        if (list.empty()) continue;
        const bool drum = spec.flags & kUnpitched;
        const std::string file = std::string("instruments/") + spec.instrument +
                                 (drum ? "" : std::string("_") + spec.art) + ".sfz";
        if (!writeText(folder + "/" + file, instrumentText(list, spec))) {
            error = "cannot write " + file;
            return false;
        }
        total += list.size();
        if (drum) {
            drums += (drums.empty() ? "" : ",") + quote(spec.instrument) + ":" + quote(file);
        } else {
            std::string &arts = pitched[spec.instrument];
            arts += (arts.empty() ? "" : ",") + artEntry(spec, file);
        }
        summary += (summary.empty() ? "" : ",") + quote(std::string(spec.instrument) + "." + spec.art) +
                   ":" + std::to_string(list.size());
    }
    if (!total) {
        error = "no recordings under " + folder + " (run tools/fetch_library.py first)";
        return false;
    }
    if (!writeText(folder + "/library.json", manifest(pitched, drums))) {
        error = "cannot write library.json";
        return false;
    }
    report = "{\"library\":" + quote(folder + "/library.json") + ",\"recordings\":" +
             std::to_string(total) + ",\"instruments\":{" + summary + "}}";
    return true;
}

} // namespace aul::studio
