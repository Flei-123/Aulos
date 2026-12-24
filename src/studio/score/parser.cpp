// SPDX-License-Identifier: MPL-2.0
// Header, sections and form of the score text.
#include "content.h"
#include "text.h"
#include "theory.h"

#include <algorithm>
#include <map>

namespace aul::studio {

double Score::seconds(double beat) const {
    double time = 0;
    for (const Section &s : sections) {
        if (beat <= s.startBeat + s.beats || &s == &sections.back())
            return time + (beat - s.startBeat) * 60.0 / s.bpm;
        time += s.beats * 60.0 / s.bpm;
    }
    return beat * 60.0 / bpm;
}

namespace {

struct SourceLine { int number; std::string text; };

struct SectionText {
    std::string name, chords;
    int bars = 0;
    double bpm = 0;
    std::vector<SourceLine> lines;
};

struct Document {
    std::string chords;
    std::vector<std::string> form;
    std::vector<SectionText> sections;
};

const std::map<std::string, float> kLevels = {
    {"ppp", 0.12f}, {"pp", 0.22f}, {"p", 0.36f},  {"mp", 0.5f},
    {"mf", 0.65f},  {"f", 0.8f},   {"ff", 0.92f}, {"fff", 1.0f},
};

/* "p<f>p": levels spread evenly over the section */
bool parseDyn(const std::string &spec, double start, double beats, std::vector<DynPoint> &out) {
    std::vector<float> levels;
    std::string word;
    for (char c : spec + "<") {
        if (c == ' ') continue;
        if (c != '<' && c != '>') { word += c; continue; }
        auto it = kLevels.find(word);
        if (it == kLevels.end()) return false;
        levels.push_back(it->second);
        word.clear();
    }
    if (levels.size() == 1) levels.push_back(levels[0]);
    for (size_t i = 0; i < levels.size(); ++i) {
        /* just short of the end, so the next section's first level wins there */
        const double at = start + beats * (double)i / (double)(levels.size() - 1);
        out.push_back({i + 1 == levels.size() ? at - 0.001 : at, levels[i]});
    }
    return true;
}

bool trackOption(Track &t, const std::string &key, const std::string &value) {
    const float v = (float)std::atof(value.c_str());
    if (key == "vol") t.gain = v;
    else if (key == "pan") t.pan = v;
    else if (key == "send") t.send = v;
    else if (key == "lowcut") t.lowcut = v;
    else if (key == "width") t.width = v;
    else if (key == "oct") t.octave = (int)v;
    else if (key == "duck") {
        const size_t colon = value.find(':');
        t.duckBy = value.substr(0, colon);
        if (colon != std::string::npos) t.duckDb = (float)std::atof(value.c_str() + colon + 1);
    } else return false;
    return true;
}

/* inst <name> = <instrument> key=value ... [fx=<json to the end of line>] */
bool parseInstrument(Score &score, std::string rest, std::string &error) {
    std::string fx;
    const size_t at = rest.find("fx=");
    if (at != std::string::npos) {
        fx = rest.substr(at + 3);
        rest.resize(at);
    }
    const std::vector<std::string> w = text::words(rest);
    if (w.size() < 3 || w[1] != "=") { error = "expected: inst <name> = <instrument> [options]"; return false; }
    Track track;
    track.name = w[0];
    track.instrument = w[2];
    track.fx = fx;
    for (size_t i = 3; i < w.size(); ++i) {
        std::string key, value;
        if (!text::option(w[i], key, value) || !trackOption(track, key, value)) {
            error = "unknown instrument option \"" + w[i] + "\" (vol pan send lowcut width oct duck fx)";
            return false;
        }
    }
    score.tracks.push_back(std::move(track));
    return true;
}

bool parseMaster(Score &score, const std::vector<std::string> &w, std::string &error) {
    for (size_t i = 1; i < w.size(); ++i) {
        std::string key, value;
        const bool isOption = text::option(w[i], key, value);
        const float v = (float)std::atof(value.c_str());
        if (isOption && key == "lufs") score.lufs = v;
        else if (isOption && key == "reverb") score.reverbDecay = v;
        else if (isOption && key == "predelay") score.predelay = v;
        else if (isOption && key == "ceiling") score.ceiling = v;
        else { error = "master knows lufs= reverb= predelay= ceiling="; return false; }
    }
    return true;
}

bool parseSectionHead(Document &doc, const std::vector<std::string> &w, std::string &error) {
    SectionText s;
    if (w.size() < 3 || (s.bars = std::atoi(w[2].c_str())) < 1 || s.bars > 999) {
        error = "expected: section <name> <bars> [tempo=..] [chords=\"..\"]";
        return false;
    }
    s.name = w[1];
    for (size_t i = 3; i < w.size(); ++i) {
        std::string key, value;
        if (text::option(w[i], key, value) && key == "tempo") s.bpm = std::atof(value.c_str());
        else if (key == "chords") s.chords = value;
        else { error = "unknown section option \"" + w[i] + "\""; return false; }
    }
    doc.sections.push_back(std::move(s));
    return true;
}

bool parseHeader(Score &score, Document &doc, const std::string &line, std::string &error) {
    std::vector<std::string> w = text::words(line);
    const std::string word = w[0];
    const std::string rest = text::trim(line.substr(word.size()));
    if (word == "title") score.title = rest;
    else if (word == "key") score.key = rest;
    else if (word == "loop") score.loop = true;
    else if (word == "masterfx") score.masterFx = rest;
    else if (word == "chords") doc.chords = rest;
    else if (word == "inst") return parseInstrument(score, rest, error);
    else if (word == "master") return parseMaster(score, w, error);
    else if (word == "form") doc.form.assign(w.begin() + 1, w.end());
    else if (w.size() < 2) { error = "unknown line \"" + word + "\""; return false; }
    else if (word == "tempo") score.bpm = std::atof(w[1].c_str());
    else if (word == "seed") score.seed = (unsigned)std::atoi(w[1].c_str());
    else if (word == "humanize") {
        score.humanizeMs = (float)std::atof(w[1].c_str());
        if (w.size() > 2) score.humanizeVel = (float)std::atof(w[2].c_str());
    } else if (word == "meter") {
        if (std::sscanf(w[1].c_str(), "%d/%d", &score.beatsPerBar, &score.beatUnit) != 2 ||
            score.beatsPerBar < 1 || score.beatUnit < 1) {
            error = "meter must look like 4/4";
            return false;
        }
    } else { error = "unknown line \"" + word + "\""; return false; }
    if (score.bpm < 20 || score.bpm > 400) { error = "tempo must be 20..400"; return false; }
    return true;
}

bool readDocument(const std::string &input, Score &score, Document &doc, std::string &error) {
    int number = 0;
    size_t at = 0;
    bool inSection = false;
    while (at <= input.size()) {
        size_t end = input.find('\n', at);
        if (end == std::string::npos) end = input.size();
        std::string line = input.substr(at, end - at);
        at = end + 1;
        ++number;
        const size_t comment = line.find('#');
        /* '#' also writes sharps (f#4): a comment needs a blank before it */
        if (comment != std::string::npos && (comment == 0 || line[comment - 1] == ' ' || line[comment - 1] == '\t'))
            line.resize(comment);
        line = text::trim(line);
        if (line.empty()) continue;
        const std::vector<std::string> w = text::words(line);
        bool ok = true;
        if (w[0] == "section") { ok = parseSectionHead(doc, w, error); inSection = true; }
        else if (w[0] == "form") ok = parseHeader(score, doc, line, error);
        else if (inSection) doc.sections.back().lines.push_back({number, line});
        else ok = parseHeader(score, doc, line, error);
        if (!ok) { error = "line " + std::to_string(number) + ": " + error; return false; }
    }
    if (doc.sections.empty()) { error = "the score has no section"; return false; }
    return true;
}

/* one chord per bar, "Dm,Bb" splits a bar, the list repeats */
bool sectionChords(const Score &score, const std::string &list, int bars, std::vector<ChordSpan> &out,
                   std::string &error) {
    const std::vector<std::string> cells = text::words(list);
    for (int bar = 0; bar < bars && !cells.empty(); ++bar) {
        std::string cell = cells[(size_t)bar % cells.size()] + ",";
        std::vector<Chord> chords;
        for (size_t from = 0, comma; (comma = cell.find(',', from)) != std::string::npos; from = comma + 1) {
            Chord chord;
            if (!parseChord(cell.substr(from, comma - from), chord)) {
                error = "unknown chord in \"" + cells[(size_t)bar % cells.size()] + "\"";
                return false;
            }
            chords.push_back(chord);
        }
        const double each = (double)score.beatsPerBar / (double)chords.size();
        for (size_t i = 0; i < chords.size(); ++i)
            out.push_back({bar * (double)score.beatsPerBar + i * each, each, chords[i]});
    }
    return true;
}

struct TrackLine { std::string name, art, dyn, content; };

bool splitTrackLine(const std::string &line, TrackLine &out) {
    const size_t colon = line.find(':');
    if (colon == std::string::npos) return false;
    std::string head = line.substr(0, colon);
    out.content = text::trim(line.substr(colon + 1));
    const size_t open = head.find('('), close = head.find(')');
    if (open != std::string::npos && close != std::string::npos && close > open) {
        out.dyn = head.substr(open + 1, close - open - 1);
        head.erase(open, close - open + 1);
    }
    const size_t mark = head.find('@');
    if (mark != std::string::npos) out.art = text::trim(head.substr(mark + 1));
    out.name = text::trim(head.substr(0, mark));
    return !out.name.empty() && out.name.find(' ') == std::string::npos;
}

int defaultOctave(const std::string &instrument) {
    static const std::map<std::string, int> octaves = {
        {"violins", 5}, {"violas", 4},  {"cellos", 3},    {"basses", 2},    {"horns", 3},
        {"trumpets", 4}, {"trombones", 3}, {"tuba", 2},   {"flute", 5},     {"oboe", 5},
        {"clarinet", 4}, {"bassoon", 2},   {"harp", 4},   {"solo_violin", 5},
        {"sub_bass", 1}, {"pulse_bass", 2}, {"braam", 2},
    };
    const size_t colon = instrument.find(':');
    auto it = octaves.find(colon == std::string::npos ? instrument : instrument.substr(colon + 1));
    return it == octaves.end() ? 4 : it->second;
}

Track &trackNamed(Score &score, const std::string &name) {
    for (Track &t : score.tracks)
        if (t.name == name) return t;
    Track t; /* an undeclared name is its own instrument */
    t.name = t.instrument = name;
    score.tracks.push_back(t);
    return score.tracks.back();
}

bool playSection(Score &score, const Document &doc, const SectionText &text, std::string &error) {
    Section section{text.name, score.totalBeats, (double)text.bars * score.beatsPerBar,
                    text.bpm > 0 ? text.bpm : score.bpm};
    std::string chords = text.chords.empty() ? doc.chords : text.chords;
    std::string sectionDyn;
    std::vector<SourceLine> tracks;
    for (const SourceLine &l : text.lines) {
        if (l.text.rfind("chords ", 0) == 0) chords = l.text.substr(7);
        else if (l.text.rfind("dyn ", 0) == 0 || l.text.rfind("dyn:", 0) == 0) sectionDyn = l.text.substr(4);
        else tracks.push_back(l);
    }
    std::vector<ChordSpan> spans;
    if (!sectionChords(score, chords, text.bars, spans, error)) {
        error = "section " + text.name + ": " + error;
        return false;
    }
    for (const ChordSpan &s : spans) score.chords.push_back({section.startBeat + s.beat, s.beats, s.chord});

    std::map<std::string, std::string> dynOf; /* track -> own dynamics here */
    for (const SourceLine &l : tracks) {
        const std::string where = "line " + std::to_string(l.number) + ": ";
        TrackLine line;
        if (!splitTrackLine(l.text, line)) { error = where + "expected <track>: <notes>"; return false; }
        Track &track = trackNamed(score, line.name);
        LineContext ctx{score, section.startBeat, section.beats, spans,
                        track.octave > -100 ? track.octave : defaultOctave(track.instrument), line.art};
        if (!expandLine(ctx, line.content, track.notes, error)) { error = where + error; return false; }
        if (!line.dyn.empty()) dynOf[line.name] = line.dyn;
    }
    for (Track &t : score.tracks) {
        auto own = dynOf.find(t.name);
        const std::string spec = own != dynOf.end() ? own->second : sectionDyn;
        if (!parseDyn(spec.empty() ? "mf" : spec, section.startBeat, section.beats, t.dyn)) {
            error = "section " + text.name + ": bad dynamics \"" + spec + "\" (ppp..fff joined by < >)";
            return false;
        }
    }
    score.sections.push_back(section);
    score.totalBeats += section.beats;
    return true;
}

} // namespace

bool parseScore(const std::string &input, Score &score, std::string &error) {
    score = Score();
    Document doc;
    if (!readDocument(input, score, doc, error)) return false;
    if (doc.form.empty())
        for (const SectionText &s : doc.sections) doc.form.push_back(s.name);
    for (const std::string &name : doc.form) {
        auto it = std::find_if(doc.sections.begin(), doc.sections.end(),
                               [&](const SectionText &s) { return s.name == name; });
        if (it == doc.sections.end()) { error = "form names unknown section \"" + name + "\""; return false; }
        if (!playSection(score, doc, *it, error)) return false;
    }
    if (score.totalSeconds() > 900) { error = "the piece is longer than 15 minutes"; return false; }
    return true;
}

} // namespace aul::studio
