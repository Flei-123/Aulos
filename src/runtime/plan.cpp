// SPDX-License-Identifier: MPL-2.0
#include "plan.h"

#include "core/math.h"

#include <algorithm>
#include <cstring>

namespace aul {
namespace {

struct Context {
    aul_system *sys;
    SwitchChoice choice;
    std::vector<Step> &out;
    bool missingCase = false;
};

/* what an outer container hands down to the events inside it */
struct Inherited {
    double offset = 0.0; /* frames */
    float volume = 1.0f, pitch = 1.0f;
};

double expand(Context &c, int eventId, Inherited from);

int pickVariant(aul_system *sys, int eventId) {
    const EventDef &def = sys->events[(size_t)eventId];
    EventState &state = sys->eventState[(size_t)eventId];
    const uint32_t count = (uint32_t)def.samples.size();
    const bool skipLast = def.noRepeat && count > 1 && state.lastVariant >= 0;
    int index = (int)(nextRandom(sys->rngState) % (skipLast ? count - 1 : count));
    if (skipLast && index >= state.lastVariant) ++index;
    state.lastVariant = index;
    return index;
}

double randomDelay(aul_system *sys, const EventDef &def) {
    float seconds = def.delayMin;
    if (def.delayMax > def.delayMin)
        seconds += (def.delayMax - def.delayMin) * 0.5f * (1.0f + randomBipolar(sys->rngState));
    return (double)seconds * (double)sys->sampleRate;
}

/* Returns the frame at which the voice ends, for chains. */
double addVoice(Context &c, int eventId, const Inherited &from) {
    const EventDef &def = c.sys->events[(size_t)eventId];
    Step step;
    step.eventId = eventId;
    step.sourceId = def.samples[(size_t)pickVariant(c.sys, eventId)];
    const float volume = from.volume * def.volume * (1.0f + def.volumeRandom * randomBipolar(c.sys->rngState));
    const float pitch = from.pitch * def.pitch * (1.0f + def.pitchRandom * randomBipolar(c.sys->rngState));
    step.volume = std::max(0.0f, volume);
    step.pitch = std::max(0.01f, pitch);
    step.delayFrames = (uint32_t)from.offset;
    double length = 0.0;
    if (!def.stream) {
        const double frames = (double)c.sys->samples[(size_t)step.sourceId].frames;
        if (def.randomStart > 0.0f) {
            const double unit = 0.5 * (1.0 + (double)randomBipolar(c.sys->rngState));
            step.cursor = std::min(frames - 1.0, unit * (double)def.randomStart * frames);
        }
        length = (frames - step.cursor) / (double)step.pitch;
    }
    c.out.push_back(step);
    return from.offset + length;
}

int switchCase(Context &c, const EventDef &def) {
    std::string value = def.defaultCase;
    if (c.choice.group && c.choice.value && def.switchGroup == c.choice.group) {
        value = c.choice.value;
    } else {
        auto global = c.sys->switches.find(def.switchGroup);
        if (global != c.sys->switches.end()) value = global->second;
    }
    for (const std::string *wanted : {static_cast<const std::string *>(&value), &def.defaultCase})
        for (size_t i = 0; i < def.caseNames.size(); ++i)
            if (def.caseNames[i] == *wanted) return def.children[i];
    return -1;
}

double expandContainer(Context &c, const EventDef &def, const Inherited &from) {
    if (def.kind == EventKind::Switch) {
        const int child = switchCase(c, def);
        if (child >= 0) return expand(c, child, from);
        c.missingCase = true;
        return from.offset;
    }
    double end = from.offset;
    Inherited next = from;
    for (int child : def.children) {
        const double childEnd = expand(c, child, next);
        end = std::max(end, childEnd);
        if (def.kind == EventKind::Chain) next.offset = childEnd;
    }
    return end;
}

double expand(Context &c, int eventId, Inherited from) {
    const EventDef &def = c.sys->events[(size_t)eventId];
    from.offset += randomDelay(c.sys, def);
    if (def.kind == EventKind::Samples) return addVoice(c, eventId, from);
    from.volume *= def.volume;
    from.pitch *= def.pitch;
    return expandContainer(c, def, from);
}

} // namespace

bool buildPlan(aul_system *sys, int eventId, const SwitchChoice &choice, std::vector<Step> &out) {
    Context context{sys, choice, out};
    expand(context, eventId, Inherited());
    return !out.empty() && !context.missingCase;
}

} // namespace aul
