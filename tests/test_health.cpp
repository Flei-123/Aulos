// SPDX-License-Identifier: MPL-2.0
// r3: a host can tell why it is silent, bad numbers never reach the mixer and
// one voice can be stopped on its own.
#include "aulos.h"
#include "harness.h"
#include "runtime/bus.h"

#include <limits>

using harness::check;

static float peakAfter(aul_system *sys, uint32_t frames) {
    std::vector<float> out(frames * 2);
    aul_render(sys, out.data(), frames);
    float peak = 0;
    for (float v : out) peak = std::fmax(peak, std::isfinite(v) ? std::fabs(v) : 1e9f);
    aul_update(sys);
    return peak;
}

int main() {
    aul_config config = {48000, 8, 0, "assets"};
    aul_system *sys = nullptr;
    check("offline system opens", aul_create(&config, &sys) == AUL_OK);
    check("bank loads", aul_load_bank(sys, "examples/test_bank.json") == AUL_OK, aul_last_error(sys));

    aul_health health;
    aul_get_health(sys, &health);
    check("offline: no device reported", !health.device_open && !health.device_running);
    check("sample rate is reported", health.sample_rate == 48000);

    const aul_instance a = aul_play(sys, "dc");
    const aul_instance b = aul_play(sys, "dc_on_music");
    peakAfter(sys, 256);
    aul_stop(sys, a, 0.0f);
    peakAfter(sys, 256);
    check("one voice stops, the other keeps playing", !aul_is_playing(sys, a) && aul_is_playing(sys, b));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float before = peakAfter(sys, 512);
    aul_set_volume(sys, b, nan);
    aul_set_pitch(sys, b, std::numeric_limits<float>::infinity());
    aul_set_bus_volume(sys, "music", nan);
    check("NaN and Inf from the host are ignored", peakAfter(sys, 512) == before);

    aul::BusGraph graph;
    graph.findOrCreate("master");
    graph.rebuildOrder();
    std::vector<float> out(256, 0.0f);
    graph.buses[0]->buffer[3] = nan;
    check("a poisoned bus is reported", !graph.foldDown(out.data(), 128, 48000));
    bool finite = true;
    for (float v : out) finite &= std::isfinite(v);
    check("a poisoned bus reaches the output as silence", finite);

    aul_destroy(sys);
    return harness::report();
}
