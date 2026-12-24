// SPDX-License-Identifier: MPL-2.0
#include "factories.h"

#include <cstring>

namespace aul::fx {
namespace {

struct Entry {
    const char *type;
    Factory make;
};

const Entry kEffects[] = {
    {"eq", makeEq},           {"compressor", makeCompressor}, {"delay", makeDelay},
    {"saturation", makeSaturation}, {"reverb", makeReverb},   {"convolution", makeConvolution},
};

/* keys consumed by the factory or the mixer rather than being numbers */
bool isStructuralKey(const std::string &key) {
    return key == "type" || key == "sidechain" || key == "bands" || key == "file";
}

bool applyParams(Effect &effect, const auljson::Value &spec, std::string &error) {
    for (const auto &member : spec.object) {
        if (isStructuralKey(member.first)) continue;
        int index = effect.paramIndex(member.first);
        if (index < 0 || member.second.type != auljson::Type::Number) {
            error = "effect \"" + spec.memberString("type", "") + "\" has no number parameter \"" +
                    member.first + "\"; known:";
            for (const ParamSpec &p : effect.params()) error += " " + p.name;
            return false;
        }
        effect.set(index, (float)member.second.number);
    }
    return true;
}

} // namespace

std::unique_ptr<Effect> create(const auljson::Value &spec, const Context &context, std::string &error) {
    const std::string type = spec.memberString("type", "");
    for (const Entry &entry : kEffects) {
        if (type != entry.type) continue;
        std::unique_ptr<Effect> effect = entry.make(spec, context, error);
        if (!effect || !applyParams(*effect, spec, error)) return nullptr;
        effect->sidechain = spec.memberString("sidechain", "");
        effect->reset();
        return effect;
    }
    error = "unknown effect type \"" + type + "\"; known:";
    for (const Entry &entry : kEffects) error += std::string(" ") + entry.type;
    return nullptr;
}

} // namespace aul::fx
