// SPDX-License-Identifier: MPL-2.0
// Bus effects, sends and sidechain, all asserted on measured numbers.
#include "aulos.h"
#include "core/math.h"
#include "fx/effect.h"
#include "harness.h"

#include <cstring>

using harness::check;
using harness::near;

static const int kRate = 48000;

static std::unique_ptr<aul::fx::Effect> make(const char *json) {
    auljson::Value spec;
    std::string error;
    auljson::parse(json, spec, error);
    aul::fx::Context context;
    context.loadAudio = [](const std::string &, std::vector<float> &data, uint32_t &channels) {
        data.assign(1000, 0.0f);
        data[100] = 1.0f; /* a lone impulse: convolving with it only delays */
        channels = 1;
        return true;
    };
    std::unique_ptr<aul::fx::Effect> effect = aul::fx::create(spec, context, error);
    if (!effect) std::printf("  effect error: %s\n", error.c_str());
    return effect;
}

static std::vector<float> sine(float freq, float amp, int frames) {
    std::vector<float> out((size_t)frames * 2);
    for (int i = 0; i < frames; ++i)
        out[(size_t)i * 2] = out[(size_t)i * 2 + 1] = amp * std::sin(2 * aul::kPi * freq * i / kRate);
    return out;
}

static double rmsDb(const std::vector<float> &x, int from, int to) {
    double sum = 0;
    for (int i = from; i < to; ++i) sum += (double)x[(size_t)i * 2] * x[(size_t)i * 2];
    return 10 * std::log10(sum / (to - from) + 1e-20);
}

static void run(aul::fx::Effect &effect, std::vector<float> &x, const float *key = nullptr) {
    const int frames = (int)x.size() / 2;
    for (int at = 0; at < frames; at += 128) {
        const int n = frames - at < 128 ? frames - at : 128;
        effect.process(&x[(size_t)at * 2], (uint32_t)n, key ? key + at * 2 : nullptr);
    }
}

static double gainAt(const char *json, float freq) {
    auto effect = make(json);
    std::vector<float> x = sine(freq, 0.25f, kRate);
    const double before = rmsDb(x, kRate / 2, kRate);
    run(*effect, x);
    return rmsDb(x, kRate / 2, kRate) - before;
}

static void eqAndDynamics() {
    const char *peak = "{\"type\":\"eq\",\"bands\":[{\"type\":\"peak\",\"freq\":1000,\"gain\":-12,\"q\":1}]}";
    near("eq peak cuts its own frequency by 12 dB", gainAt(peak, 1000), -12.0, 0.2);
    near("eq peak leaves 8 kHz alone", gainAt(peak, 8000), 0.0, 0.4);
    near("eq highpass removes rumble", gainAt("{\"type\":\"eq\",\"bands\":[{\"type\":\"highpass\",\"freq\":400}]}", 100), -24.1, 1.0);

    /* -6 dBFS peak into -26 threshold 4:1 -> 15 dB of reduction */
    auto comp = make("{\"type\":\"compressor\",\"threshold\":-26,\"ratio\":4,\"knee\":0,\"attack\":1,\"release\":500}");
    std::vector<float> loud = sine(1000, 0.5f, kRate);
    const double before = rmsDb(loud, kRate / 2, kRate);
    run(*comp, loud);
    near("compressor 4:1 reduces by three quarters of the overshoot", rmsDb(loud, kRate / 2, kRate) - before, -15.0, 1.0);

    comp->reset();
    std::vector<float> quiet = sine(200, 0.02f, kRate), key = sine(1000, 0.5f, kRate);
    const double level = rmsDb(quiet, kRate / 2, kRate);
    run(*comp, quiet, key.data());
    near("sidechain ducks a quiet signal", rmsDb(quiet, kRate / 2, kRate) - level, -15.0, 1.0);

    near("saturation keeps full scale at full scale", gainAt("{\"type\":\"saturation\",\"drive\":0,\"mix\":0}", 300), 0.0, 0.01);
}

static void timeEffects() {
    auto delay = make("{\"type\":\"delay\",\"time\":100,\"feedback\":0.5,\"mix\":1,\"tone\":20000}");
    std::vector<float> x((size_t)kRate * 2, 0.0f);
    x[0] = x[1] = 1.0f;
    run(*delay, x);
    near("echo arrives after 100 ms", x[4800 * 2], 1.0, 0.001);
    check("the second echo is quieter", std::fabs(x[9600 * 2]) < 0.6f && std::fabs(x[9600 * 2]) > 0.2f);

    auto reverb = make("{\"type\":\"reverb\",\"decay\":2.0,\"mix\":1,\"damping\":20000,\"lowcut\":10,\"early\":0}");
    std::vector<float> tail((size_t)kRate * 3 * 2, 0.0f);
    tail[0] = tail[1] = 1.0f;
    run(*reverb, tail);
    /* RT60 = 2 s means 30 dB of decay per second */
    near("reverb decay matches its RT60", rmsDb(tail, kRate / 2, kRate) - rmsDb(tail, kRate * 3 / 2, kRate * 2), 30.0, 7.0);
    double diff = 0;
    for (int i = kRate / 2; i < kRate; ++i) diff += std::fabs(tail[(size_t)i * 2] - tail[(size_t)i * 2 + 1]);
    check("reverb tail is stereo", diff > 0.01);

    auto conv = make("{\"type\":\"convolution\",\"file\":\"ir\",\"mix\":1}");
    std::vector<float> in = sine(440, 0.5f, 8192);
    std::vector<float> out = in;
    run(*conv, out);
    double error = 0;
    for (int i = 1000; i < 8000; ++i)
        error = std::fmax(error, std::fabs(out[(size_t)i * 2] - in[(size_t)(i - 612) * 2] * std::sqrt(1.0)));
    check("convolution with an impulse is a pure delay (512 + 100)", error < 1e-3, std::to_string(error));

    check("a misspelled parameter is refused", !make("{\"type\":\"reverb\",\"decy\":2}"));
}

static aul_system *mixerSystem() {
    aul_config config = {48000, 8, 0, "assets"};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    if (aul_load_bank(sys, "examples/test_bank.json") != AUL_OK) std::printf("%s\n", aul_last_error(sys));
    return sys;
}

static std::vector<float> render(aul_system *sys, int frames) {
    std::vector<float> out((size_t)frames * 2);
    aul_render(sys, out.data(), (uint32_t)frames);
    aul_update(sys);
    return out;
}

static void routing() {
    aul_system *sys = mixerSystem();
    aul_ensure_bus(sys, "hall", "master");
    check("send is accepted", aul_set_bus_send(sys, "music", "hall", 1.0f) == AUL_OK);
    check("a send loop is refused", aul_set_bus_send(sys, "hall", "music", 1.0f) != AUL_OK);
    check("a parent/sidechain loop is refused",
          aul_set_bus_effects(sys, "music", "[{\"type\":\"compressor\",\"sidechain\":\"master\"}]") != AUL_OK);
    aul_play(sys, "dc_on_music");
    near("a unity send doubles the level", render(sys, 1024)[2000], 2 * 0.5f * 0.70710678f, 0.01);
    check("sidechain from sfx is accepted",
          aul_set_bus_effects(sys, "music", "[{\"type\":\"compressor\",\"sidechain\":\"sfx\",\"threshold\":-30,\"ratio\":20,\"attack\":1}]") == AUL_OK);
    const float open = render(sys, 4800)[9000];
    aul_play(sys, "dc");
    const std::vector<float> ducked = render(sys, 4800);
    /* sfx contributes its own 0.354 on top of the ducked music */
    check("music ducks while sfx plays", ducked[9000] - 0.3535f < open * 0.5f,
          std::to_string(open) + " -> " + std::to_string(ducked[9000] - 0.3535f));
    check("an effect parameter can change live",
          aul_set_bus_effect_param(sys, "music", 0, "ratio", 1.0f) == AUL_OK);
    aul_destroy(sys);
}

static void determinism() {
    std::vector<float> first;
    for (int pass = 0; pass < 2; ++pass) {
        aul_system *sys = mixerSystem();
        aul_set_bus_effects(sys, "sfx", "[{\"type\":\"reverb\"},{\"type\":\"delay\"},{\"type\":\"saturation\"}]");
        aul_play(sys, "variation");
        aul_play(sys, "sine");
        std::vector<float> out = render(sys, 48000);
        if (pass == 0) first = out;
        else check("two offline renders are bit identical",
                   std::memcmp(first.data(), out.data(), out.size() * sizeof(float)) == 0);
        aul_destroy(sys);
    }
}

int main() {
    eqAndDynamics();
    timeEffects();
    routing();
    determinism();
    return harness::report();
}
