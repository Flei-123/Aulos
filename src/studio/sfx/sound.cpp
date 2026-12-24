// SPDX-License-Identifier: MPL-2.0
// Recipe -> wav file(s) -> bank event.
#include "sound.h"

#include "core/math.h"
#include "fx/effect.h"
#include "studio/check/loudness.h"
#include "studio/json_out.h"
#include "studio/synth/patch.h"

#include <algorithm>

namespace aul::studio {
namespace {

constexpr float kMaxSeconds = 60.0f;

bool applyFx(const auljson::Value &list, Clip &clip, std::string &error) {
    fx::Context context;
    context.sampleRate = kRate;
    for (const auljson::Value &spec : list.array) {
        std::unique_ptr<fx::Effect> effect = fx::create(spec, context, error);
        if (!effect) return false;
        for (size_t at = 0; at < clip.frames(); at += 128)
            effect->process(&clip.data[at * 2], (uint32_t)std::min<size_t>(128, clip.frames() - at), nullptr);
    }
    return true;
}

/* the last 60 ms fade into the first: periodic material stays in phase, so a
 * linear crossfade neither bumps nor dips */
void makeLoop(Clip &clip, size_t length) {
    const size_t fade = std::min(clip.frames() - length, (size_t)(kRate * 6 / 100));
    for (size_t i = 0; i < fade; ++i) {
        const float u = (float)i / (float)fade;
        for (int c = 0; c < 2; ++c)
            clip.data[i * 2 + c] = clip.data[i * 2 + c] * u + clip.data[(length + i) * 2 + c] * (1.0f - u);
    }
    clip.resize(length);
}

void trimAndFade(Clip &clip) {
    size_t end = clip.frames();
    while (end > 480 && std::fabs(clip.data[(end - 1) * 2]) < 3e-4f && std::fabs(clip.data[(end - 1) * 2 + 1]) < 3e-4f) --end;
    clip.resize(end);
    const size_t fade = std::min<size_t>(end, 240);
    for (size_t i = 0; i < fade; ++i)
        for (int c = 0; c < 2; ++c) clip.data[(end - 1 - i) * 2 + c] *= (float)i / (float)fade;
}

bool render(const auljson::Value &recipe, const Patch &patch, unsigned seed, Clip &clip, std::string &error) {
    const float duration = (float)recipe.memberNumber("duration", 1.0);
    if (!(duration > 0.01f) || duration > kMaxSeconds) {
        error = "\"duration\" must be 0.01 .. 60 seconds";
        return false;
    }
    const bool loop = recipe.memberBool("loop", false);
    const size_t length = (size_t)(duration * kRate);
    clip = Clip();
    clip.resize(length);
    /* a loop needs material past its end to cross into its beginning */
    renderPatch(patch, 0.0f, duration + (loop ? 0.1f : 0.0f), 1.0f, seed, clip, 0);
    if (!loop) clip.grow(length + (size_t)(recipe.memberNumber("tail", 1.5) * kRate));
    const auljson::Value *list = recipe.find("fx");
    if (list && !applyFx(*list, clip, error)) return false;
    if (loop) {
        /* run the loop once more so the effects start in their steady state */
        makeLoop(clip, length);
    } else {
        trimAndFade(clip);
    }
    const float peak = clip.peak();
    if (peak < 1e-5f) {
        error = "the recipe renders as silence";
        return false;
    }
    clip.scale(dbToGain((float)recipe.memberNumber("peak", -1.0)) / peak);
    return true;
}

void setMember(auljson::Value &object, const std::string &key, const auljson::Value &value) {
    for (auto &member : object.object)
        if (member.first == key) { member.second = value; return; }
    object.object.push_back({key, value});
}

/* replaces the event of the same name, keeps everything else of the bank */
bool updateBank(const std::string &path, const std::string &name, const std::vector<std::string> &files,
                const auljson::Value &recipe, std::string &error) {
    auljson::Value bank, event;
    std::string text = "{\"buses\":[{\"name\":\"master\"},{\"name\":\"sfx\",\"parent\":\"master\"},"
                       "{\"name\":\"music\",\"parent\":\"master\"},{\"name\":\"ui\",\"parent\":\"master\"}],"
                       "\"events\":[]}";
    readText(path, text);
    if (!auljson::parse(text, bank, error) || !bank.isObject()) {
        error = path + " is not a bank: " + error;
        return false;
    }
    event.type = auljson::Type::Object;
    setMember(event, "name", jsonString(name));
    setMember(event, "bus", jsonString(recipe.memberString("bus", "sfx")));
    auljson::Value samples;
    samples.type = auljson::Type::Array;
    for (const std::string &f : files) samples.array.push_back(jsonString(f));
    setMember(event, "samples", samples);
    if (recipe.memberBool("loop", false)) {
        auljson::Value yes;
        yes.type = auljson::Type::Bool;
        yes.boolean = true;
        setMember(event, "loop", yes);
    }
    if (const auljson::Value *extra = recipe.find("event"))
        for (const auto &member : extra->object) setMember(event, member.first, member.second);

    auljson::Value events;
    events.type = auljson::Type::Array;
    if (const auljson::Value *old = bank.find("events"))
        for (const auljson::Value &e : old->array)
            if (e.memberString("name", "") != name) events.array.push_back(e);
    events.array.push_back(event);
    setMember(bank, "events", events);
    if (writeText(path, dump(bank) + "\n")) return true;
    error = "cannot write " + path;
    return false;
}

bool safeName(const std::string &name) {
    return !name.empty() && name.size() < 80 &&
           std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
}

} // namespace

bool buildSound(const SoundRequest &request, std::string &report, std::string &error) {
    auljson::Value recipe;
    Patch patch;
    if (!safeName(request.name)) { error = "name may only use letters, digits, _ and -"; return false; }
    if (!auljson::parse(request.recipe, recipe, error) || !parsePatch(recipe, request.baseDir, patch, error))
        return false;
    const size_t slash = request.bankPath.find_last_of('/');
    std::string dir = request.outDir;
    if (dir.empty() && !request.bankPath.empty()) dir = slash == std::string::npos ? "." : request.bankPath.substr(0, slash);
    if (dir.empty() || !makeDirs(dir)) { error = "no output folder"; return false; }

    const int variations = std::max(1, std::min(16, request.variations));
    std::vector<std::string> files;
    std::string entries;
    for (int i = 0; i < variations; ++i) {
        Clip clip;
        const unsigned seed = request.seed + (unsigned)recipe.memberNumber("seed", 0) + (unsigned)i * 101u;
        if (!render(recipe, patch, seed, clip, error)) return false;
        const std::string file = request.name + (variations > 1 ? "_" + std::to_string(i + 1) : "") + ".wav";
        if (!writeWav(dir + "/" + file, clip)) { error = "cannot write " + dir + "/" + file; return false; }
        const Loudness loud = measureLoudness(clip);
        files.push_back(file);
        entries += (i ? "," : "") + std::string("{\"file\":") + quote(dir + "/" + file) + ",\"seconds\":" +
                   number((double)clip.frames() / kRate) + ",\"lufs\":" + number(loud.integrated) +
                   ",\"peak_db\":" + number(loud.samplePeakDb) + "}";
    }
    if (!request.bankPath.empty() && !updateBank(request.bankPath, request.name, files, recipe, error)) return false;
    report = "{\"event\":" + quote(request.name) + ",\"bank\":" + quote(request.bankPath) + ",\"files\":[" + entries + "]}";
    return true;
}

} // namespace aul::studio
