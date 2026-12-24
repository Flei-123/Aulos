// SPDX-License-Identifier: MPL-2.0
// A parsed piece: every note with its absolute beat, ready to be rendered.
// The text format is documented in docs/STUDIO.md.
#ifndef AUL_STUDIO_SCORE_H
#define AUL_STUDIO_SCORE_H

#include <string>
#include <vector>

namespace aul::studio {

struct Note {
    double beat = 0, beats = 1;
    int midi = 60;
    float accent = 1.0f;
    float length = 0.95f;      /* share of `beats` the note is held */
    std::string art;           /* articulation, "" = the instrument's default */
    std::string drum;          /* drum lines: kit piece instead of a pitch */
};

struct DynPoint { double beat; float level; };

struct Track {
    std::string name, instrument;
    float gain = 0.0f;         /* dB */
    float pan = 2.0f;          /* -1..1, 2 = the instrument's seat */
    float send = -1.0f;        /* to the hall, -1 = default */
    float lowcut = -1.0f;      /* Hz, -1 = the instrument's default */
    float width = 1.0f;
    int octave = -100;         /* -100 = the instrument's default */
    std::string fx;            /* JSON effect array */
    std::string duckBy;        /* track whose level pushes this one down */
    float duckDb = 6.0f;
    std::vector<Note> notes;
    std::vector<DynPoint> dyn; /* sorted by beat */
};

struct Section {
    std::string name;
    double startBeat = 0, beats = 0, bpm = 120;
};

struct Chord {
    std::vector<int> tones;    /* semitones above C, root first */
    int bass = 0;
    std::string name;
};

struct ChordSpan { double beat, beats; Chord chord; };

struct Score {
    std::string title, key, masterFx;
    double bpm = 120;
    int beatsPerBar = 4, beatUnit = 4;
    unsigned seed = 1;
    float humanizeMs = 7.0f, humanizeVel = 0.06f;
    float lufs = -16.0f, ceiling = -1.0f;
    float reverbDecay = 2.6f, predelay = 25.0f;
    bool loop = false;
    std::vector<Track> tracks;
    std::vector<Section> sections; /* in playing order */
    std::vector<ChordSpan> chords;
    double totalBeats = 0;

    double seconds(double beat) const;
    double totalSeconds() const { return seconds(totalBeats); }
};

/* error names the line */
bool parseScore(const std::string &text, Score &out, std::string &error);

} // namespace aul::studio

#endif
