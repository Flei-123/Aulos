// SPDX-License-Identifier: MPL-2.0
// SFZ text -> regions with group and global inheritance.
#include "sampler.h"

#include "core/files.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace aul::studio {
namespace {

using Opcodes = std::map<std::string, std::string>;

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

/* Values may contain spaces (file names), so a value ends where the next
 * "word=" or "<header>" begins. */
template <class OnHeader, class OnOpcode>
void tokenize(const std::string &line, OnHeader header, OnOpcode opcode) {
    size_t at = 0;
    while (at < line.size()) {
        if (std::isspace((unsigned char)line[at])) { ++at; continue; }
        if (line[at] == '<') {
            const size_t close = line.find('>', at);
            if (close == std::string::npos) return;
            header(line.substr(at + 1, close - at - 1));
            at = close + 1;
            continue;
        }
        const size_t equals = line.find('=', at);
        if (equals == std::string::npos) return;
        size_t end = line.find('<', equals);
        const size_t next = line.find('=', equals + 1);
        if (next != std::string::npos && (end == std::string::npos || next < end)) {
            const size_t space = line.find_last_of(" \t", next);
            end = space == std::string::npos || space < equals ? next : space;
        }
        if (end == std::string::npos) end = line.size();
        opcode(trim(line.substr(at, equals - at)), trim(line.substr(equals + 1, end - equals - 1)));
        at = end;
    }
}

double num(const Opcodes &o, const char *key, double fallback) {
    auto it = o.find(key);
    return it == o.end() ? fallback : std::atof(it->second.c_str());
}

int key(const Opcodes &o, const char *name, int fallback) {
    auto it = o.find(name);
    if (it == o.end()) return fallback;
    const int n = noteNumber(it->second);
    return n < 0 ? fallback : n;
}

Region makeRegion(const Opcodes &o, const std::string &dir) {
    Region r;
    std::string file = o.at("sample");
    std::replace(file.begin(), file.end(), '\\', '/');
    auto path = o.find("default_path");
    r.sample = joinPath(dir, (path == o.end() ? "" : path->second) + file);
    const int single = key(o, "key", -1);
    r.lokey = key(o, "lokey", single >= 0 ? single : 0);
    r.hikey = key(o, "hikey", single >= 0 ? single : 127);
    r.center = key(o, "pitch_keycenter", single >= 0 ? single : 60);
    r.lovel = (int)num(o, "lovel", 0);
    r.hivel = (int)num(o, "hivel", 127);
    r.seqLength = std::max(1, (int)num(o, "seq_length", 1));
    r.seqPosition = (int)num(o, "seq_position", 1);
    r.lorand = (float)num(o, "lorand", 0);
    r.hirand = (float)num(o, "hirand", 1);
    r.volume = (float)num(o, "volume", 0);
    r.pan = (float)num(o, "pan", 0) / 100.0f;
    r.tune = (float)(num(o, "tune", 0) + 100.0 * num(o, "transpose", 0));
    r.offset = num(o, "offset", 0);
    auto mode = o.find("loop_mode");
    r.loop = mode != o.end() && mode->second.rfind("loop_", 0) == 0;
    r.loopStart = num(o, "loop_start", 0);
    r.loopEnd = num(o, "loop_end", 0);
    r.loopCrossfade = (float)num(o, "loop_crossfade", 0.05);
    r.attack = (float)num(o, "ampeg_attack", 0.001);
    r.hold = (float)num(o, "ampeg_hold", 0);
    r.decay = (float)num(o, "ampeg_decay", 0);
    r.sustain = (float)num(o, "ampeg_sustain", 100);
    r.release = (float)std::max(0.001, num(o, "ampeg_release", 0.15));
    return r;
}

} // namespace

int noteNumber(const std::string &text) {
    if (text.empty()) return -1;
    if (std::isdigit((unsigned char)text[0])) {
        const int n = std::atoi(text.c_str());
        return n <= 127 ? n : -1;
    }
    static const int kSemitone[7] = {9, 11, 0, 2, 4, 5, 7}; /* a b c d e f g */
    const int letter = std::tolower((unsigned char)text[0]) - 'a';
    if (letter < 0 || letter > 6) return -1;
    size_t at = 1;
    int n = kSemitone[letter];
    if (at < text.size() && text[at] == '#') { ++n; ++at; }
    else if (at < text.size() && text[at] == 'b') { --n; ++at; }
    if (at >= text.size() || (!std::isdigit((unsigned char)text[at]) && text[at] != '-')) return -1;
    n += 12 * (std::atoi(text.c_str() + at) + 1);
    return n >= 0 && n <= 127 ? n : -1;
}

bool SampledInstrument::parse(const std::string &text, const std::string &baseDir, std::string &error) {
    Opcodes control, global, group, region;
    Opcodes *target = &global;
    bool inRegion = false;
    auto flush = [&] {
        if (inRegion && region.count("sample")) regions_.push_back(makeRegion(region, baseDir));
        inRegion = false;
    };
    auto header = [&](const std::string &name) {
        flush();
        if (name == "control") target = &control;
        else if (name == "global" || name == "master") { target = &global; group.clear(); }
        else if (name == "group") { group.clear(); target = &group; }
        else if (name == "region") {
            region = control;
            for (const Opcodes *from : {&global, &group})
                for (const auto &kv : *from) region[kv.first] = kv.second;
            target = &region;
            inRegion = true;
        }
    };
    regions_.clear();
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        const size_t comment = line.find("//");
        if (comment != std::string::npos) line.resize(comment);
        tokenize(line, header, [&](const std::string &k, const std::string &v) { (*target)[k] = v; });
        at = end + 1;
    }
    flush();
    if (regions_.empty()) error = "no <region> with a sample";
    return !regions_.empty();
}

bool SampledInstrument::load(const std::string &path, std::string &error) {
    std::string text;
    if (!readText(path, text)) {
        error = "cannot read instrument " + path;
        return false;
    }
    const size_t slash = path.find_last_of('/');
    if (parse(text, slash == std::string::npos ? "" : path.substr(0, slash), error)) return true;
    error = path + ": " + error;
    return false;
}

} // namespace aul::studio
