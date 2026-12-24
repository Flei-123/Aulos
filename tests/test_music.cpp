// SPDX-License-Identifier: MPL-2.0
// Adaptive music: layers change on bar lines only, stay in step and repeat
// exactly. 120 bpm, so a bar is 96000 frames and a beat 24000.
#include "aulos.h"
#include "core/math.h"
#include "harness.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>

using harness::check;
using harness::near;

static const int kRate = 48000;
static const int kBar = 96000, kBeat = 24000;

static std::vector<float> tone(float hz, int frames, float amp) {
    std::vector<float> out((size_t)frames * 2);
    for (int i = 0; i < frames; ++i)
        out[(size_t)i * 2] = out[(size_t)i * 2 + 1] = amp * std::sin(2 * aul::kPi * hz * i / kRate);
    return out;
}

/* level of one frequency in a slice (Goertzel) */
static double level(const std::vector<float> &x, int from, int count, double hz) {
    double re = 0, im = 0;
    for (int i = 0; i < count; ++i) {
        const double a = 2.0 * aul::kPi * hz * (from + i) / kRate;
        re += x[(size_t)(from + i) * 2] * std::cos(a);
        im += x[(size_t)(from + i) * 2] * std::sin(a);
    }
    return 2.0 * std::sqrt(re * re + im * im) / count;
}

struct Run {
    std::vector<float> audio;
    std::vector<aul_music_change> changes;
    aul_health health;
    bool ok = false;
};

/* 6 bars: intensity 0.8 asked in bar 1, a stinger in bar 3, silence asked in bar 4 */
static Run play(const std::string &dir) {
    Run run;
    aul_config config = {};
    config.asset_root = dir.c_str();
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    run.ok = aul_load_bank(sys, (dir + "/bank.json").c_str()) == AUL_OK &&
             aul_music_start(sys, "theme", 0.0f) == AUL_OK;
    if (!run.ok) std::printf("  %s\n", aul_last_error(sys));
    run.audio.resize((size_t)kBar * 6 * 2);
    for (int at = 0; at < kBar * 6; at += 800) {
        if (at == kBar + 30400) aul_music_set_intensity(sys, 0.8f);
        if (at == kBar * 3 + 4800) aul_music_stinger(sys, "hit");
        if (at == kBar * 4 + 4800) aul_music_set_intensity(sys, 0.2f);
        aul_render(sys, run.audio.data() + (size_t)at * 2, 800);
        aul_music_change change;
        while (aul_music_poll(sys, &change)) run.changes.push_back(change);
    }
    aul_get_health(sys, &run.health);
    aul_destroy(sys);
    return run;
}

int main() {
    const char *base = std::getenv("TMPDIR");
    std::string dir = std::string(base ? base : "/tmp") + "/aulos-music-XXXXXX";
    if (!mkdtemp(&dir[0])) return 1;
    harness::writeWav(dir + "/pad.wav", tone(200, kBar, 0.2f), 2, kRate);
    harness::writeWav(dir + "/drums.wav", tone(1000, kBar, 0.2f), 2, kRate);
    harness::writeWav(dir + "/hit.wav", tone(3000, 9600, 0.3f), 2, kRate);
    if (FILE *f = std::fopen((dir + "/bank.json").c_str(), "wb")) {
        std::fputs("{\"music\":[{\"name\":\"theme\",\"tempo\":120,\"beats_per_bar\":4,\"fade_beats\":0.5,"
                   "\"layers\":[{\"file\":\"pad.wav\"},{\"file\":\"drums.wav\",\"from\":0.5}],"
                   "\"stingers\":[{\"name\":\"hit\",\"file\":\"hit.wav\",\"quantize\":\"beat\"}]}]}", f);
        std::fclose(f);
    }

    const Run a = play(dir);
    check("a music bank loads and starts", a.ok);
    near("layer one plays from the start", level(a.audio, 4800, 9600, 200), 0.2, 0.01);
    near("layer two is silent at intensity 0", level(a.audio, 4800, 9600, 1000), 0, 0.002);
    near("no change before the bar line", level(a.audio, kBar * 2 - 9600, 9600, 1000), 0, 0.002);
    near("layer two is in after half a beat of fading", level(a.audio, kBar * 2 + 12000, 9600, 1000), 0.2, 0.01);
    near("the loop keeps its level in bar 3", level(a.audio, kBar * 2 + 48000, 9600, 200), 0.2, 0.01);
    near("no stinger before the beat", level(a.audio, kBar * 3 + 12000, 9600, 3000), 0, 0.003);
    near("the stinger starts on the beat", level(a.audio, kBar * 3 + kBeat, 9600, 3000), 0.3, 0.02);
    near("layer two is out again from bar 5", level(a.audio, kBar * 5 + 24000, 9600, 1000), 0, 0.002);
    near("two changes were logged", (double)a.changes.size(), 2, 0);
    if (a.changes.size() == 2) {
        near("first change on bar line 2", a.changes[0].bar, 2, 0);
        near("both layers audible", a.changes[0].layers, 3, 0);
        near("second change on bar line 5", a.changes[1].seconds, 10.0, 1e-6);
        near("one layer audible", a.changes[1].layers, 1, 0);
    }
    near("no layer starved", (double)a.health.stream_underruns, 0, 0);
    const Run b = play(dir);
    check("the same calls give the same samples", a.audio == b.audio);

    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    return harness::report();
}
