// SPDX-License-Identifier: MPL-2.0
// The command table behind aul_studio_run.
#include "aulos_studio.h"

#include "studio/check/check.h"
#include "studio/check/reference.h"
#include "studio/json_out.h"
#include "studio/sampler/sampler.h"
#include "studio/score/build.h"
#include "studio/score/orchestra.h"

#include <cstdlib>
#include <cstring>

namespace aul::studio {
namespace {

struct Params {
    const auljson::Value &v;
    std::string str(const char *key, const std::string &fallback = "") const {
        return v.memberString(key, fallback.c_str());
    }
    float num(const char *key, float fallback) const { return (float)v.memberNumber(key, fallback); }
};

std::string parentOf(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

std::string libraryDir(const Params &p) {
    const std::string given = p.str("library");
    if (!given.empty()) return given;
    if (const char *env = std::getenv("AULOS_LIBRARY")) return env;
    const char *home = std::getenv("HOME");
    return home ? std::string(home) + "/.cache/aulos/vsco2" : "";
}

/* "score" is a file; "text" is the score itself */
bool scoreText(const Params &p, std::string &text, std::string &base, std::string &error) {
    text = p.str("text");
    base = p.str("base", ".");
    if (!text.empty()) return true;
    const std::string path = p.str("score");
    if (path.empty() || !readText(path, text)) {
        error = "need \"score\" (a readable score file) or \"text\"";
        return false;
    }
    base = p.str("base", parentOf(path));
    return true;
}

bool musicBuild(const Params &p, std::string &data, std::string &error) {
    MusicRequest r;
    if (!scoreText(p, r.score, r.baseDir, error)) return false;
    r.outWav = p.str("out");
    r.stemsDir = p.str("stems");
    r.libraryDir = libraryDir(p);
    if (r.outWav.empty() || !makeDirs(parentOf(r.outWav))) {
        error = "need \"out\": the wav file to write";
        return false;
    }
    return buildMusic(r, data, error);
}

bool musicLibrary(const Params &p, std::string &data, std::string &error) {
    return scanLibrary(libraryDir(p), data, error);
}

bool musicInstruments(const Params &p, std::string &data, std::string &error) {
    Orchestra orchestra;
    if (!orchestra.open(libraryDir(p), error)) return false;
    data = orchestra.describe();
    return true;
}

bool soundCheck(const Params &p, std::string &data, std::string &error) {
    CheckRequest r;
    r.file = p.str("file");
    r.stemsDir = p.str("stems");
    r.picture = p.str("picture");
    r.profile = p.str("profile", "orchestral");
    std::string base;
    if ((!p.str("score").empty() || !p.str("text").empty()) && !scoreText(p, r.score, base, error)) return false;
    if (r.profile != "none" && !findProfile(r.profile) && !p.str("profile").empty()) {
        error = "unknown profile \"" + r.profile + "\"";
        return false;
    }
    return checkSound(r, data, error);
}

struct Command {
    const char *name;
    bool (*run)(const Params &, std::string &, std::string &);
    const char *help;
};

const Command kCommands[] = {
    {"music.build", musicBuild, "score|text, out, stems?, library?"},
    {"music.instruments", musicInstruments, "library?"},
    {"music.library", musicLibrary, "library?: measure the recordings and write the instruments"},
    {"sound.check", soundCheck, "file, score?, stems?, picture?, profile?"},
};

std::string run(const std::string &command, const std::string &json) {
    auljson::Value params;
    std::string error, data;
    if (!auljson::parse(json.empty() ? "{}" : json, params, error))
        return "{\"ok\":false,\"error\":" + quote("parameters are not JSON: " + error) + "}";
    if (command == "help") {
        for (const Command &c : kCommands)
            data += (data.empty() ? "{" : ",") + quote(c.name) + ":" + quote(c.help);
        return "{\"ok\":true,\"data\":" + data + "}}";
    }
    for (const Command &c : kCommands) {
        if (command != c.name) continue;
        if (c.run(Params{params}, data, error)) return "{\"ok\":true,\"data\":" + data + "}";
        return "{\"ok\":false,\"error\":" + quote(error) + "}";
    }
    return "{\"ok\":false,\"error\":" + quote("unknown command " + command) + "}";
}

} // namespace
} // namespace aul::studio

extern "C" char *aul_studio_run(const char *command, const char *params) {
    const std::string reply = aul::studio::run(command ? command : "", params ? params : "");
    char *out = (char *)std::malloc(reply.size() + 1);
    if (out) std::memcpy(out, reply.c_str(), reply.size() + 1);
    return out;
}

extern "C" void aul_studio_free(char *reply) { std::free(reply); }
