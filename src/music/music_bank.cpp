// SPDX-License-Identifier: MPL-2.0
// The "music" array of a bank.
#include "bank/bank_files.h"
#include "bank/keys.h"
#include "core/json.h"
#include "runtime/system.h"

namespace aul {
namespace {

bool parseLayers(aul_system *sys, const auljson::Value &entry, MusicSet &set) {
    const auljson::Value *layers = entry.find("layers");
    if (!layers || !layers->isArray() || layers->array.empty() || layers->array.size() > kMaxMusicLayers) {
        sys->lastError = "music \"" + set.name + "\" needs 1 to 8 layers";
        return false;
    }
    for (const auljson::Value &l : layers->array) {
        if (!checkKeys(l, {"file", "from", "to", "volume"}, "layer of music \"" + set.name + "\"", sys->lastError))
            return false;
        MusicLayer layer;
        layer.stream = loadStreamSource(sys, l.memberString("file", ""));
        if (layer.stream < 0) return false; /* lastError already set */
        layer.from = (float)l.memberNumber("from", 0.0);
        layer.to = (float)l.memberNumber("to", 1.0);
        layer.volume = (float)l.memberNumber("volume", 1.0);
        set.layers.push_back(layer);
    }
    return true;
}

bool parseStingers(aul_system *sys, const auljson::Value &entry, MusicSet &set) {
    const auljson::Value *stingers = entry.find("stingers");
    if (!stingers) return true;
    for (const auljson::Value &s : stingers->array) {
        if (!checkKeys(s, {"name", "file", "quantize", "volume"}, "stinger of music \"" + set.name + "\"",
                       sys->lastError))
            return false;
        MusicStinger stinger;
        stinger.name = s.memberString("name", "");
        stinger.sample = loadSample(sys, s.memberString("file", ""));
        if (stinger.sample < 0) return false;
        const std::string quantize = s.memberString("quantize", "beat");
        if (quantize != "now" && quantize != "beat" && quantize != "bar") {
            sys->lastError = "music \"" + set.name + "\": unknown quantize \"" + quantize + "\"";
            return false;
        }
        stinger.quantize = quantize == "now" ? STINGER_NOW : (quantize == "bar" ? STINGER_BAR : STINGER_BEAT);
        stinger.volume = (float)s.memberNumber("volume", 1.0);
        set.stingers.push_back(stinger);
    }
    return true;
}

} // namespace

bool loadMusicSets(aul_system *sys, const auljson::Value &list) {
    for (const auljson::Value &entry : list.array) {
        MusicSet set;
        set.name = entry.memberString("name", "");
        if (!checkKeys(entry, {"name", "bus", "tempo", "beats_per_bar", "fade_beats", "layers", "stingers"},
                       "music \"" + set.name + "\"", sys->lastError))
            return false;
        set.bus = sys->mix.findOrCreate(entry.memberString("bus", "music"));
        set.tempo = entry.memberNumber("tempo", 120.0);
        set.beatsPerBar = (int)entry.memberNumber("beats_per_bar", 4.0);
        set.fadeBeats = entry.memberNumber("fade_beats", 1.0);
        if (set.name.empty() || set.tempo < 20 || set.tempo > 400 || set.beatsPerBar < 1) {
            sys->lastError = "music needs a name, a tempo of 20..400 and beats_per_bar";
            return false;
        }
        if (!parseLayers(sys, entry, set) || !parseStingers(sys, entry, set)) return false;
        /* a reloaded bank replaces the set of the same name */
        bool replaced = false;
        for (MusicSet &old : sys->musicSets)
            if (old.name == set.name) { old = set; replaced = true; }
        if (!replaced) sys->musicSets.push_back(std::move(set));
    }
    return true;
}

} // namespace aul
