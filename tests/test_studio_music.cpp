// SPDX-License-Identifier: MPL-2.0
// Sampler, synth, score and music.build, all asserted on measured numbers.
#include "studio_fixture.h"

#include "aulos.h"
#include "studio/check/loudness.h"
#include "studio/check/pitch.h"
#include "studio/sampler/sampler.h"
#include "studio/score/score.h"
#include "studio/synth/patch.h"

#include <cstring>

using harness::check;
using harness::near;
using namespace aul::studio;

static double rms(const Clip &clip, size_t from, size_t to) {
    double sum = 0;
    for (size_t i = from * 2; i < to * 2 && i < clip.data.size(); ++i) sum += (double)clip.data[i] * clip.data[i];
    return std::sqrt(sum / (double)std::max<size_t>((to - from) * 2, 1));
}

static Clip playNote(SampledInstrument &sampler, int midi, float velocity, float gate, uint32_t turn) {
    Clip out;
    std::string error;
    if (!sampler.play(midi, velocity, gate, turn, 7, out, 0, 1.0f, error)) std::printf("  %s\n", error.c_str());
    return out;
}

static void testSampler(const std::string &dir) {
    harness::writeWav(dir + "/a4.wav", fixture::tone(440, 1.0, 0.5f), 2, kRate);
    harness::writeWav(dir + "/loud.wav", fixture::tone(440, 1.0, 0.9f), 2, kRate);
    harness::writeWav(dir + "/second.wav", fixture::tone(440, 1.0, 0.25f), 2, kRate);
    writeText(dir + "/t.sfz",
              "<group> pitch_keycenter=69 ampeg_release=0.05 seq_length=2\n"
              "<region> sample=a4.wav lovel=0 hivel=90 seq_position=1\n"
              "<region> sample=second.wav lovel=0 hivel=90 seq_position=2\n"
              "<region> sample=loud.wav lovel=91 hivel=127 seq_position=1\n"
              "<region> sample=loud.wav lovel=91 hivel=127 seq_position=2\n");
    SampledInstrument sampler;
    std::string error;
    check("sfz loads", sampler.load(dir + "/t.sfz", error), error);

    for (int midi : {69, 76, 62}) {
        const Clip note = playNote(sampler, midi, 0.4f, 0.5f, 0);
        const double cents = 100.0 * (midiFromHz(detectPitch(note, 4800).hz) - midi);
        near(("transposed to midi " + std::to_string(midi) + ", cents off").c_str(), cents, 0, 3);
    }
    const double first = rms(playNote(sampler, 69, 0.4f, 0.5f, 0), 4800, 9600);
    near("round robin: second take is 6 dB softer", aul::gainToDb((float)(rms(playNote(sampler, 69, 0.4f, 0.5f, 1), 4800, 9600) / first)), -6, 0.3);
    near("velocity layer: hard hit uses the loud take", aul::gainToDb((float)(rms(playNote(sampler, 69, 1.0f, 0.5f, 0), 4800, 9600) / first)), 5.1, 0.3);
    const Clip released = playNote(sampler, 69, 0.4f, 0.2f, 0);
    check("release silences the note after the gate", rms(released, 12000, released.frames()) < 0.001);

    writeText(dir + "/l.sfz",
              "<region> sample=a4.wav pitch_keycenter=69 loop_mode=loop_continuous loop_start=12000 "
              "loop_end=40000 loop_crossfade=0.05 ampeg_release=0.05\n");
    SampledInstrument looped;
    check("looped sfz loads", looped.load(dir + "/l.sfz", error), error);
    const Clip held = playNote(looped, 69, 0.5f, 3.0f, 0);
    near("loop holds a 1 s recording for 3 s, level dB", aul::gainToDb((float)(rms(held, 120000, 130000) / rms(held, 4800, 9600))), 0, 3.5);
}

static void testSynth() {
    auljson::Value spec;
    std::string error;
    auljson::parse(presetJson("sub_bass"), spec, error);
    Patch patch;
    check("preset parses", parsePatch(spec, ".", patch, error), error);
    Clip a, b;
    renderPatch(patch, 110.0f, 0.8f, 1.0f, 3, a, 0);
    renderPatch(patch, 110.0f, 0.8f, 1.0f, 3, b, 0);
    near("synth plays the asked pitch, Hz", detectPitch(a, 4800).hz, 110, 0.5);
    check("same seed renders the same samples", a.data == b.data);
    for (const std::string &name : presetNames()) {
        auljson::Value json;
        Patch p;
        Clip clip;
        const bool ok = auljson::parse(presetJson(name), json, error) && parsePatch(json, ".", p, error);
        if (ok) renderPatch(p, 220.0f, 0.5f, 1.0f, 5, clip, 0);
        check(("preset " + name + " sounds and stays finite").c_str(),
              ok && clip.peak() > 0.01f && std::isfinite(clip.peak()), error);
    }
}

static void testParser() {
    Score score;
    std::string error;
    const std::string text = "tempo 120\nchords Dm Bb\n"
                             "section a 2\n violins: d5:2 r:2 | f5:4\n violas: hold voices=2\n"
                             " cellos @spic: arp \"1 5 8 5\" step=1/8\n kick: kick \"X...x...X...x...\"\n";
    check("score parses", parseScore(text, score, error), error);
    near("two bars at 120 bpm, seconds", score.totalSeconds(), 4.0, 1e-9);
    near("melody notes", (double)score.tracks[0].notes.size(), 2, 0);
    near("held chords: two voices, two bars", (double)score.tracks[1].notes.size(), 4, 0);
    near("arpeggio fills both bars in eighths", (double)score.tracks[2].notes.size(), 16, 0);
    near("drum pattern hits", (double)score.tracks[3].notes.size(), 8, 0);
    near("arpeggio follows the chord change (Bb root)", score.tracks[2].notes[8].midi % 12, 10, 0);

    Score bad;
    check("wrong bar length names the line",
          !parseScore("tempo 100\nsection a 2\n x: c4:3 | c4:4\n", bad, error) && error.find("line 3") == 0, error);
    check("unknown chord is refused", !parseScore("chords Hx\nsection a 1\n x: hold\n", bad, error), error);
}

static void testBuild(const std::string &dir) {
    writeText(dir + "/p.score",
              "tempo 120\nseed 4\nmaster lufs=-16\nchords Am F\n"
              "inst pad = synth:warm_pad\ninst bass = synth:sub_bass duck=beat\ninst beat = synth:kick\n"
              "section a 4\n dyn p<f\n pad: hold\n bass: arp \"1 1\" step=1/2\n beat: kick \"X...\" step=1/4\n");
    const std::string common = "{\"score\":\"" + dir + "/p.score\",\"library\":\"\",\"out\":\"" + dir;
    const auljson::Value one = fixture::run("music.build", common + "/one.wav\",\"stems\":\"" + dir + "/stems\"}");
    const auljson::Value two = fixture::run("music.build", common + "/two.wav\"}");
    check("music.build succeeds", one.memberBool("ok", false) && two.memberBool("ok", false));
    near("mix reaches the asked loudness, LUFS", fixture::number(one, "lufs"), -16, 0.6);
    check("true peak stays under the ceiling", fixture::number(one, "true_peak_db") <= -0.9);
    std::vector<uint8_t> a, b;
    std::string textA, textB;
    check("two renders are bit identical", readText(dir + "/one.wav", textA) && readText(dir + "/two.wav", textB) && textA == textB);
    Clip stem;
    check("one stem per track", readClip(dir + "/stems/pad.wav", stem) && readClip(dir + "/stems/bass.wav", stem) &&
                                    readClip(dir + "/stems/beat.wav", stem));
}

static void testGameSet(const std::string &dir) {
    writeText(dir + "/l.score", "tempo 120\nloop\ninst pad = synth:warm_pad\ninst beat = synth:kick\n"
                                "section a 2\n pad: a3:4 | e3:4\n beat: kick \"X...\" step=1/4\n");
    const std::string head = "{\"score\":\"" + dir + "/l.score\",\"library\":\"\",\"out\":\"" + dir +
                             "/loop.wav\",\"bank\":\"" + dir + "/bank.json\",\"set\":";
    const auljson::Value built = fixture::run(
        "music.build", head + "{\"name\":\"chase\",\"layers\":[{\"tracks\":[\"pad\"]},"
                              "{\"tracks\":[\"beat\"],\"from\":0.5}]}}");
    check("music.build writes a music set", built.memberBool("ok", false));
    Clip loop, layer;
    readClip(dir + "/loop.wav", loop);
    readClip(dir + "/music/chase/layer1.wav", layer);
    near("a looped layer is exactly two bars long, frames", (double)layer.frames(), 4.0 * kRate, 0);
    near("so is the mix", (double)loop.frames(), 4.0 * kRate, 0);

    aul_config config = {};
    config.asset_root = dir.c_str();
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    check("the runtime loads and starts the set",
          aul_load_bank(sys, (dir + "/bank.json").c_str()) == AUL_OK && aul_music_start(sys, "chase", 1.0f) == AUL_OK,
          aul_last_error(sys));
    aul_destroy(sys);
    check("an unknown track is refused",
          !fixture::run("music.build", head + "{\"name\":\"x\",\"layers\":[{\"tracks\":[\"nope\"]}]}}")
               .memberBool("ok", true));
}

int main() {
    fixture::Scratch scratch;
    testSampler(scratch.dir);
    testSynth();
    testParser();
    testBuild(scratch.dir);
    testGameSet(scratch.dir);
    return harness::report();
}
