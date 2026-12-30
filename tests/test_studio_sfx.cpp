// SPDX-License-Identifier: MPL-2.0
// sound.build: every template renders, lands in a bank the runtime loads, and
// repeats for the same seed.
#include "studio_fixture.h"

#include "aulos.h"
#include "studio/check/measure.h"
#include "studio/check/pitch.h"

using harness::check;
using harness::near;
using namespace aul::studio;

static std::string file(const std::string &path) {
    std::string out;
    readText(path, out);
    return out;
}

static const char *kTemplates[] = {"impact", "whoosh", "riser", "engine", "laser", "door", "thunder", "footstep"};

static void testTemplates(const std::string &dir) {
    const std::string bank = dir + "/bank.json";
    for (const char *name : kTemplates) {
        const std::string params = std::string("{\"name\":\"") + name + "\",\"template\":\"" + name +
                                   "\",\"bank\":\"" + bank + "\"}";
        const bool ok = fixture::run("sound.build", params).memberBool("ok", false);
        Clip clip;
        const bool read = ok && readClip(dir + "/" + name + ".wav", clip);
        check((std::string(name) + " renders, peaks near -1 dB, no click").c_str(),
              read && std::fabs(aul::gainToDb(clip.peak()) + 1.0f) < 0.2f && findClicks(clip).empty(),
              read ? "peak " + std::to_string(aul::gainToDb(clip.peak())) : "");
    }
    aul_config config = {}; /* offline: no device */
    config.asset_root = dir.c_str();
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    check("the runtime loads the built bank", sys && aul_load_bank(sys, bank.c_str()) == AUL_OK,
          sys ? aul_last_error(sys) : "");
    for (const char *name : kTemplates)
        check((std::string("event exists: ") + name).c_str(), sys && aul_event_exists(sys, name));
    aul_destroy(sys);
}

static void testSeeds(const std::string &dir) {
    const std::string head = "{\"name\":\"hit\",\"template\":\"impact\",\"seed\":5,\"dir\":\"" + dir;
    fixture::run("sound.build", head + "/a\",\"variations\":2}");
    fixture::run("sound.build", head + "/b\",\"variations\":2}");
    check("same seed, same bytes", !file(dir + "/a/hit_1.wav").empty() && file(dir + "/a/hit_1.wav") == file(dir + "/b/hit_1.wav"));
    check("variations differ", file(dir + "/a/hit_1.wav") != file(dir + "/a/hit_2.wav"));
}

/* a recording that changes from 300 to 900 Hz after one second */
static void testRecording(const std::string &dir) {
    Clip source;
    source.data = fixture::tone(300, 1.0);
    const std::vector<float> second = fixture::tone(900, 1.0);
    source.data.insert(source.data.end(), second.begin(), second.end());
    writeWav(dir + "/source.wav", source);
    const std::string recipe = "{\"duration\":0.5,\"tail\":0,\"layers\":[{\"source\":\"sample\",\"file\":\"" + dir +
                               "/source.wav\",\"start\":1.2}]}";
    fixture::run("sound.build", "{\"name\":\"cut\",\"dir\":\"" + dir + "\",\"recipe\":" + recipe + "}");
    Clip cut;
    const bool read = readClip(dir + "/cut.wav", cut);
    const Pitch pitch = read ? detectPitch(cut, 4800) : Pitch();
    check("a layer starts in the middle of its recording", std::fabs(pitch.hz - 900.0f) < 5.0f, std::to_string(pitch.hz));
}

/* energy above `hz` over all of it */
static double brightShare(const Clip &clip, double hz) {
    const double keep = std::exp(-2.0 * aul::kPi * hz / aul::studio::kRate);
    double low[2] = {}, bright = 0, all = 0;
    for (size_t i = 0; i < clip.frames(); ++i) {
        const double x = clip.data[i * 2];
        low[0] += (1 - keep) * (x - low[0]);
        const double once = x - low[0];
        low[1] += (1 - keep) * (once - low[1]);
        bright += (once - low[1]) * (once - low[1]);
        all += x * x;
    }
    return all > 0 ? bright / all : 1;
}

static void testLoopAndErrors(const std::string &dir) {
    fixture::run("sound.build", "{\"name\":\"motor\",\"template\":\"engine\",\"rpm\":3000,\"dir\":\"" + dir + "\"}");
    Clip loop;
    readClip(dir + "/motor.wav", loop);
    const float seam = loop.frames() ? std::fabs(loop.data[(loop.frames() - 1) * 2] - loop.data[0]) : 1;
    check("engine loop closes without a jump", seam < 0.12f, "seam " + std::to_string(seam));
    const double bright = brightShare(loop, 1500);
    check("an engine heard for hours keeps out of the ear's most sensitive octaves", bright < 0.003,
          "share above 1.5 kHz " + std::to_string(bright));

    check("a typo in a recipe is refused",
          !fixture::run("sound.build", "{\"name\":\"x\",\"dir\":\"" + dir +
                                           "\",\"recipe\":{\"layers\":[{\"source\":\"saw\",\"cutof\":200}]}}")
               .memberBool("ok", true));
    check("a name that leaves the folder is refused",
          !fixture::run("sound.build", "{\"name\":\"../x\",\"template\":\"laser\",\"dir\":\"" + dir + "\"}")
               .memberBool("ok", true));
}

int main() {
    fixture::Scratch scratch;
    testTemplates(scratch.dir);
    testSeeds(scratch.dir);
    testRecording(scratch.dir);
    testLoopAndErrors(scratch.dir);
    return harness::report();
}
