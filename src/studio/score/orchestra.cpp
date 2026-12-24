// SPDX-License-Identifier: MPL-2.0
#include "orchestra.h"

#include "studio/json_out.h"

namespace aul::studio {

bool Orchestra::open(const std::string &libraryDir, std::string &error) {
    dir_ = libraryDir;
    std::string text;
    if (libraryDir.empty() || !readText(libraryDir + "/library.json", text)) return true;
    std::string parseError;
    if (auljson::parse(text, manifest_, parseError)) return true;
    error = libraryDir + "/library.json: " + parseError;
    return false;
}

SampledInstrument *Orchestra::sampled(const std::string &file, std::string &error) {
    auto it = sampled_.find(file);
    if (it != sampled_.end()) return it->second.get();
    std::unique_ptr<SampledInstrument> instrument(new SampledInstrument());
    if (!instrument->load(dir_ + "/" + file, error)) return nullptr;
    return (sampled_[file] = std::move(instrument)).get();
}

bool Orchestra::patch(const std::string &key, const std::string &json, const std::string &baseDir,
                      Player &out, std::string &error) {
    auto it = patches_.find(key);
    if (it == patches_.end()) {
        auljson::Value spec;
        std::unique_ptr<Patch> parsed(new Patch());
        if (!auljson::parse(json, spec, error) || !parsePatch(spec, baseDir, *parsed, error)) {
            error = key + ": " + error;
            return false;
        }
        it = patches_.emplace(key, std::move(parsed)).first;
    }
    out.patch = it->second.get();
    return true;
}

bool Orchestra::instrument(const std::string &name, const std::string &art, const std::string &baseDir,
                           Player &out, std::string &error) {
    out = Player();
    if (name.rfind("patch:", 0) == 0) {
        std::string json;
        if (!readText(baseDir + "/" + name.substr(6), json)) {
            error = "cannot read " + name;
            return false;
        }
        return patch(name, json, baseDir, out, error);
    }
    const bool forcedSynth = name.rfind("synth:", 0) == 0;
    const std::string plain = forcedSynth ? name.substr(6) : name;
    const auljson::Value *list = manifest_.find("instruments");
    const auljson::Value *entry = forcedSynth || !list ? nullptr : list->find(plain.c_str());
    if (entry) {
        const auljson::Value *arts = entry->find("arts");
        const std::string wanted = art.empty() ? "sustain" : art;
        const auljson::Value *a = arts ? arts->find(wanted.c_str()) : nullptr;
        if (!a) {
            error = plain + " has no articulation \"" + wanted + "\"";
            if (arts)
                for (const auto &kv : arts->object) error += " " + kv.first;
            return false;
        }
        out.ring = a->memberBool("ring", false);
        out.pan = (float)entry->memberNumber("pan", 0);
        out.lowcut = (float)entry->memberNumber("lowcut", 0);
        out.lead = out.ring || wanted == "spic" || wanted == "stac" ? 0.0f : (float)entry->memberNumber("lead", 0);
        out.sampled = sampled(a->memberString("file", ""), error);
        return out.sampled != nullptr;
    }
    if (const char *json = presetJson(plain)) return patch(plain, json, baseDir, out, error);
    error = "unknown instrument \"" + name + "\"; available: " + describe();
    return false;
}

bool Orchestra::drum(const std::string &name, const std::string &baseDir, Player &out, std::string &error) {
    const auljson::Value *kit = manifest_.find("drums");
    const std::string file = kit ? kit->memberString(name.c_str(), "") : "";
    if (file.empty()) return instrument(name, "", baseDir, out, error);
    out = Player();
    out.ring = true;
    out.sampled = sampled(file, error);
    return out.sampled != nullptr;
}

std::string Orchestra::describe() const {
    std::string out = "{\"recorded\":{";
    bool first = true;
    if (const auljson::Value *list = manifest_.find("instruments")) {
        for (const auto &kv : list->object) {
            out += std::string(first ? "" : ",") + quote(kv.first) + ":[";
            if (const auljson::Value *arts = kv.second.find("arts"))
                for (size_t i = 0; i < arts->object.size(); ++i)
                    out += (i ? "," : "") + quote(arts->object[i].first);
            out += "]";
            first = false;
        }
    }
    out += "},\"recorded_drums\":[";
    if (const auljson::Value *kit = manifest_.find("drums"))
        for (size_t i = 0; i < kit->object.size(); ++i) out += (i ? "," : "") + quote(kit->object[i].first);
    out += "],\"synth\":[";
    const std::vector<std::string> names = presetNames();
    for (size_t i = 0; i < names.size(); ++i) out += (i ? "," : "") + quote(names[i]);
    return out + "]}";
}

} // namespace aul::studio
