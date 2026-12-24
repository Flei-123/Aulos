// SPDX-License-Identifier: MPL-2.0
// The four kinds of track lines: melody, hold, arp/hits and drum patterns.
#include "content.h"
#include "text.h"
#include "theory.h"

#include "studio/sampler/sampler.h"

#include <algorithm>
#include <cmath>

namespace aul::studio {
namespace {

constexpr double kEps = 1e-6;

const Chord *chordAt(const LineContext &ctx, double beat) {
    for (const ChordSpan &span : ctx.chords)
        if (beat < span.beat + span.beats - kEps) return &span.chord;
    return ctx.chords.empty() ? nullptr : &ctx.chords.back().chord;
}

Note makeNote(const LineContext &ctx, double beat, double beats, int midi) {
    Note n;
    n.beat = beat;
    n.beats = beats;
    n.midi = midi;
    n.art = ctx.art;
    return n;
}

/* --- melody: d4:2 [f4 a4]:4 r:1 | ------------------------------------- */

struct Token {
    std::vector<int> pitches; /* empty = rest */
    double beats = -1;
    float accent = 1.0f, length = 0.95f;
    bool tie = false;
};

bool parsePitches(const std::string &head, Token &t) {
    if (head == "r") return true;
    const std::vector<std::string> names =
        head[0] == '[' ? text::words(head.substr(1, head.size() - 2)) : std::vector<std::string>{head};
    for (const std::string &name : names) {
        const int midi = noteNumber(name);
        if (midi < 0) return false;
        t.pitches.push_back(midi);
    }
    return !t.pitches.empty();
}

bool parseToken(std::string word, Token &t) {
    while (!word.empty() && std::string(">'_~").find(word.back()) != std::string::npos) {
        if (word.back() == '>') t.accent *= 1.3f;
        if (word.back() == '\'') t.length = 0.4f;
        if (word.back() == '_') t.length = 1.06f;
        if (word.back() == '~') t.tie = true;
        word.pop_back();
    }
    const size_t bang = word.find('!');
    if (bang != std::string::npos) {
        t.accent *= (float)text::fraction(word.substr(bang + 1));
        word.resize(bang);
    }
    const size_t colon = word.find(':');
    if (colon != std::string::npos) {
        t.beats = text::fraction(word.substr(colon + 1));
        if (t.beats <= 0) return false;
        word.resize(colon);
    }
    return !word.empty() && t.accent > 0 && parsePitches(word, t);
}

/* like words(), but a [chord] is one token */
std::vector<std::string> melodyWords(const std::string &content) {
    std::vector<std::string> out;
    std::string word;
    int depth = 0;
    for (char c : content) {
        if (c == '[') ++depth;
        if (c == ']') --depth;
        if (depth == 0 && (c == ' ' || c == '\t' || c == '|')) {
            if (!word.empty()) out.push_back(word);
            word.clear();
            if (c == '|') out.push_back("|");
        } else word += c;
    }
    if (!word.empty()) out.push_back(word);
    return out;
}

/* one pass of the written melody, beats relative to its start */
bool readMelody(const LineContext &ctx, const std::string &content, std::vector<Note> &out,
                double &length, std::string &error) {
    double at = 0, beats = 1, barStart = 0;
    std::vector<size_t> tied;
    int bar = 1;
    for (const std::string &word : melodyWords(content)) {
        if (word == "|") {
            const double filled = at - barStart;
            const double bars = filled / ctx.score.beatsPerBar;
            if (filled > kEps && std::fabs(bars - std::round(bars)) > 1e-4) {
                error = "bar " + std::to_string(bar) + " has " + std::to_string(filled).substr(0, 5) +
                        " beats, expected " + std::to_string(ctx.score.beatsPerBar);
                return false;
            }
            barStart = at;
            ++bar;
            continue;
        }
        Token t;
        if (!parseToken(word, t)) {
            error = "cannot read note \"" + word + "\"";
            return false;
        }
        if (t.beats > 0) beats = t.beats;
        std::vector<size_t> nowTied;
        for (int midi : t.pitches) {
            auto held = std::find_if(tied.begin(), tied.end(), [&](size_t i) { return out[i].midi == midi; });
            size_t index;
            if (held != tied.end()) {
                index = *held;
                out[index].beats += beats;
            } else {
                Note n = makeNote(ctx, at, beats, midi);
                n.accent = t.accent;
                n.length = t.length;
                index = out.size();
                out.push_back(n);
            }
            if (t.tie) nowTied.push_back(index);
        }
        tied = nowTied;
        at += beats;
    }
    length = at;
    return true;
}

bool expandMelody(const LineContext &ctx, const std::string &content, std::vector<Note> &out,
                  std::string &error) {
    std::vector<Note> once;
    double length = 0;
    if (!readMelody(ctx, content, once, length, error)) return false;
    if (length <= kEps) return true;
    if (length > ctx.beats + 1e-4) {
        error = "melody has " + std::to_string(length).substr(0, 5) + " beats, the section only " +
                std::to_string(ctx.beats).substr(0, 5);
        return false;
    }
    /* a shorter figure repeats until the section is full */
    for (double offset = 0; offset < ctx.beats - kEps; offset += length)
        for (Note n : once) {
            if (offset + n.beat >= ctx.beats - kEps) break;
            n.beat += offset + ctx.start;
            out.push_back(n);
        }
    return true;
}

/* --- hold: the chords as long notes ------------------------------------ */

bool expandHold(const LineContext &ctx, const std::vector<std::string> &words, std::vector<Note> &out,
                std::string &error) {
    int voices = 3;
    std::string pick;
    for (size_t i = 1; i < words.size(); ++i) {
        std::string key, value;
        if (text::option(words[i], key, value) && key == "voices") voices = std::atoi(value.c_str());
        else if (words[i] == "top" || words[i] == "root" || words[i] == "bass") pick = words[i];
        else {
            error = "hold knows voices=N, top, root and bass, not \"" + words[i] + "\"";
            return false;
        }
    }
    if (voices < 1 || voices > 8) voices = 3;
    std::vector<int> previous;
    for (const ChordSpan &span : ctx.chords) {
        previous = voiceChord(span.chord, ctx.octave, voices, previous);
        std::vector<int> play = previous;
        if (pick == "top") play = {previous.back()};
        if (pick == "root") play = {chordDegree(span.chord, ctx.octave, 1)};
        if (pick == "bass") play = {12 * (ctx.octave + 1) + span.chord.bass};
        for (int midi : play) {
            Note n = makeNote(ctx, ctx.start + span.beat, span.beats, midi);
            n.length = 1.03f;
            out.push_back(n);
        }
    }
    return true;
}

/* --- step patterns ------------------------------------------------------ */

struct Pattern {
    std::string steps; /* one char per step, spaces and bar lines removed */
    bool once = false, atEnd = false;
};

/* Calls hit(beat, beats, step char). '-' prolongs the hit before it. */
template <class Hit>
void walk(const LineContext &ctx, const Pattern &p, double step, Hit hit) {
    const size_t count = p.steps.size();
    const double length = step * (double)count;
    double offset = p.atEnd ? std::max(0.0, ctx.beats - length) : 0.0;
    for (; offset < ctx.beats - kEps; offset += length) {
        for (size_t i = 0; i < count; ++i) {
            if (p.steps[i] == '.' || p.steps[i] == '-') continue;
            size_t held = 1;
            while (i + held < count && p.steps[i + held] == '-') ++held;
            const double at = offset + step * (double)i;
            if (at >= ctx.beats - kEps) break;
            hit(at, std::min(step * (double)held, ctx.beats - at), p.steps[i]);
        }
        if (p.once || p.atEnd) break;
    }
}

float stepAccent(char c) { return c == 'X' ? 1.25f : (c == 'o' ? 0.55f : (c == 'r' ? 0.75f : 1.0f)); }

/* degrees separated by blanks: "1 5 8 - . x" */
bool expandArp(const LineContext &ctx, const std::string &degrees, double step, std::vector<Note> &out,
               std::string &error) {
    const std::vector<std::string> cells = text::words(degrees);
    if (cells.empty()) { error = "empty arp pattern"; return false; }
    Pattern p;
    for (const std::string &c : cells) p.steps += c == "." ? '.' : (c == "-" ? '-' : '*');
    bool ok = true;
    walk(ctx, p, step, [&](double at, double beats, char) {
        const std::string &cell = cells[(size_t)std::llround(at / step) % cells.size()];
        const Chord *chord = chordAt(ctx, at);
        if (!chord) return;
        std::vector<int> pitches;
        if (cell == "x" || cell == "X") pitches = voiceChord(*chord, ctx.octave, 3, {});
        else pitches = {chordDegree(*chord, ctx.octave, std::atoi(cell.c_str()))};
        for (int midi : pitches) {
            if (midi < 0) { ok = false; error = "unknown degree \"" + cell + "\""; return; }
            Note n = makeNote(ctx, ctx.start + at, beats, midi);
            /* the downbeat of each group of four drives the figure */
            const long index = std::llround(at / step);
            n.accent = index % 4 == 0 ? 1.15f : (index % 2 == 0 ? 0.95f : 0.82f);
            if (cell == "X") n.accent *= 1.2f;
            n.length = 0.9f;
            out.push_back(n);
        }
    });
    return ok;
}

void expandDrum(const LineContext &ctx, const std::string &drum, const Pattern &p, double step,
                std::vector<Note> &out) {
    walk(ctx, p, step, [&](double at, double beats, char c) {
        Note n = makeNote(ctx, ctx.start + at, beats, 60);
        n.drum = drum;
        n.accent = stepAccent(c);
        n.length = 1.0f;
        out.push_back(n);
        if (c != 'r') return; /* r = a two stroke ruff */
        n.beat += beats * 0.5;
        out.push_back(n);
    });
}

struct PatternLine {
    std::string name, steps;
    bool once = false, atEnd = false;
};

/* name "pattern" [once|end] ... [step=1/16] */
bool readPatterns(const std::vector<std::string> &words, double beatUnit, double &step,
                  std::vector<PatternLine> &lines, std::string &error) {
    step = beatUnit / 16.0;
    for (size_t i = 0; i < words.size(); ++i) {
        std::string key, value;
        if (text::option(words[i], key, value) && key == "step") {
            step = text::fraction(value) * beatUnit;
            if (step > 0) continue;
        } else if (words[i] == "once" && !lines.empty()) { lines.back().once = true; continue; }
        else if (words[i] == "end" && !lines.empty()) { lines.back().atEnd = true; continue; }
        else if (i + 1 < words.size() && words[i + 1][0] == '"') {
            lines.push_back({words[i], text::unquote(words[i + 1])});
            ++i;
            continue;
        }
        error = "cannot read \"" + words[i] + "\" in a pattern line";
        return false;
    }
    return true;
}

bool expandPatterns(const LineContext &ctx, const std::vector<std::string> &words, std::vector<Note> &out,
                    std::string &error) {
    double step = 0;
    std::vector<PatternLine> lines;
    if (!readPatterns(words, ctx.score.beatUnit, step, lines, error)) return false;
    for (const PatternLine &line : lines) {
        if (line.name == "arp") {
            if (!expandArp(ctx, line.steps, step, out, error)) return false;
            continue;
        }
        Pattern p;
        p.once = line.once;
        p.atEnd = line.atEnd;
        for (char c : line.steps)
            if (c != ' ' && c != '|') p.steps += c;
        if (p.steps.empty() || p.steps.find_first_not_of("xXor.-") != std::string::npos) {
            error = "pattern of \"" + line.name + "\" may only use x X o r . -";
            return false;
        }
        if (line.name != "hits") {
            expandDrum(ctx, line.name, p, step, out);
            continue;
        }
        walk(ctx, p, step, [&](double at, double beats, char c) {
            const Chord *chord = chordAt(ctx, at);
            if (!chord) return;
            for (int midi : voiceChord(*chord, ctx.octave, 3, {})) {
                Note n = makeNote(ctx, ctx.start + at, beats, midi);
                n.accent = stepAccent(c);
                n.length = 0.8f;
                out.push_back(n);
            }
        });
    }
    return true;
}

} // namespace

bool expandLine(const LineContext &ctx, const std::string &content, std::vector<Note> &out,
                std::string &error) {
    const std::vector<std::string> words = text::words(content);
    if (words.empty()) return true;
    if (words[0] == "hold") return expandHold(ctx, words, out, error);
    if (content.find('"') != std::string::npos) return expandPatterns(ctx, words, out, error);
    return expandMelody(ctx, content, out, error);
}

} // namespace aul::studio
