// SPDX-License-Identifier: MPL-2.0
#include "game_set.h"

#include "studio/bank_file.h"
#include "studio/json_out.h"

#include <algorithm>

namespace aul::studio {
namespace {

/* the sum of the named stems */
bool mixTracks(const Score &score, const std::vector<Clip> &stems, const auljson::Value &layer, Clip &out,
               std::string &error) {
    const auljson::Value *tracks = layer.find("tracks");
    if (!tracks || !tracks->isArray() || tracks->array.empty()) {
        error = "every layer needs \"tracks\": [names]";
        return false;
    }
    for (const auljson::Value &wanted : tracks->array) {
        size_t i = 0;
        while (i < score.tracks.size() && score.tracks[i].name != wanted.string) ++i;
        if (i == score.tracks.size()) {
            error = "layer names unknown track \"" + wanted.string + "\"";
            return false;
        }
        out.mix(stems[i], 0);
    }
    return true;
}

bool steadyGrid(const Score &score, std::string &error) {
    if (!score.loop) { error = "adaptive music needs a \"loop\" line in the score"; return false; }
    for (const Section &s : score.sections) {
        if (s.bpm == score.sections.front().bpm) continue;
        error = "adaptive music needs one tempo for all sections";
        return false;
    }
    return true;
}

/* writes the layer files and describes them for the bank */
bool writeLayers(const Score &score, const std::vector<Clip> &stems, const auljson::Value &spec,
                 const std::string &folder, const std::string &name, auljson::Value &out, std::string &error) {
    const auljson::Value *layers = spec.find("layers");
    if (!layers || !layers->isArray() || layers->array.empty() || layers->array.size() > 8) {
        error = "\"layers\": 1 to 8 entries of {\"tracks\":[..],\"from\":0..1}";
        return false;
    }
    std::vector<Clip> mixed(layers->array.size());
    float loudest = 0.0f;
    for (size_t i = 0; i < mixed.size(); ++i) {
        if (!mixTracks(score, stems, layers->array[i], mixed[i], error)) return false;
        loudest = std::max(loudest, mixed[i].peak());
    }
    /* one common gain, so the balance between layers survives */
    const float gain = loudest > 0.98f ? 0.98f / loudest : 1.0f;
    out.type = auljson::Type::Array;
    for (size_t i = 0; i < mixed.size(); ++i) {
        const std::string file = "music/" + name + "/layer" + std::to_string(i) + ".wav";
        mixed[i].scale(gain);
        if (!writeWav(folder + "/" + file, mixed[i])) { error = "cannot write " + folder + "/" + file; return false; }
        auljson::Value entry;
        entry.type = auljson::Type::Object;
        setMember(entry, "file", jsonString(file));
        setMember(entry, "from", jsonNumber(layers->array[i].memberNumber("from", 0.0)));
        setMember(entry, "to", jsonNumber(layers->array[i].memberNumber("to", 1.0)));
        out.array.push_back(entry);
    }
    return true;
}

} // namespace

bool writeGameSet(const Score &score, const std::vector<Clip> &stems, const auljson::Value &spec,
                  const std::string &bankPath, std::string &report, std::string &error) {
    const std::string name = spec.memberString("name", "");
    if (!safeName(name)) { error = "the music set needs a \"name\" of letters, digits, _ and -"; return false; }
    if (!steadyGrid(score, error)) return false;
    const size_t slash = bankPath.find_last_of('/');
    const std::string folder = slash == std::string::npos ? "." : bankPath.substr(0, slash);
    if (!makeDirs(folder + "/music/" + name)) { error = "cannot create " + folder + "/music/" + name; return false; }

    auljson::Value entry, layers;
    entry.type = auljson::Type::Object;
    if (!writeLayers(score, stems, spec, folder, name, layers, error)) return false;
    setMember(entry, "name", jsonString(name));
    setMember(entry, "bus", jsonString("music"));
    setMember(entry, "tempo", jsonNumber(score.sections.front().bpm));
    setMember(entry, "beats_per_bar", jsonNumber(score.beatsPerBar));
    setMember(entry, "fade_beats", jsonNumber(spec.memberNumber("fade_beats", 1.0)));
    setMember(entry, "layers", layers);
    if (const auljson::Value *stingers = spec.find("stingers")) setMember(entry, "stingers", *stingers);
    if (!putBankEntry(bankPath, "music", entry, error)) return false;
    report = ",\"bank\":" + quote(bankPath) + ",\"set\":" + dump(entry);
    return true;
}

} // namespace aul::studio
