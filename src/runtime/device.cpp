// SPDX-License-Identifier: MPL-2.0
// The output device and everything a host needs to notice that it is silent.
#include "system.h"

namespace aul {

#if !defined(AULOS_NO_DEVICE)
namespace {

void countDropout(aul_system *sys, ma_uint32 frames) {
#ifdef __EMSCRIPTEN__
    /* An AudioWorklet has no clock: asking for the time there aborts the program. Callbacks are
     * counted, late ones cannot be told. */
    (void)frames;
    sys->callbacks.fetch_add(1, std::memory_order_relaxed);
#else
    const auto now = std::chrono::steady_clock::now();
    if (sys->callbacks.fetch_add(1, std::memory_order_relaxed) > 0) {
        const double gap = std::chrono::duration<double>(now - sys->lastCallback).count();
        /* Backends deliver periods unevenly; only a gap of several periods
         * plus 20 ms means the listener really heard a hole. */
        if (gap > 3.0 * (double)frames / (double)sys->sampleRate + 0.02)
            sys->dropouts.fetch_add(1, std::memory_order_relaxed);
    }
    sys->lastCallback = now;
#endif
}

void deviceCallback(ma_device *device, void *output, const void *, ma_uint32 frames) {
    aul_system *sys = (aul_system *)device->pUserData;
    countDropout(sys, frames);
    aul_render(sys, (float *)output, (uint32_t)frames);
}

} // namespace

bool openDevice(aul_system *sys) {
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format   = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate        = sys->sampleRate;
    config.dataCallback      = deviceCallback;
    config.pUserData         = sys;

    if (ma_device_init(nullptr, &config, &sys->device) != MA_SUCCESS) {
        sys->lastError = "could not open an audio device";
        return false;
    }
    sys->sampleRate = sys->device.sampleRate;
    sys->callbacks.store(0, std::memory_order_relaxed);
    if (ma_device_start(&sys->device) != MA_SUCCESS) {
        ma_device_uninit(&sys->device);
        sys->lastError = "could not start the audio device";
        return false;
    }
    sys->deviceOpen = true;
    return true;
}

void closeDevice(aul_system *sys) {
    if (!sys->deviceOpen) return;
    ma_device_stop(&sys->device);
    ma_device_uninit(&sys->device);
    sys->deviceOpen = false;
}

AudioPause::AudioPause(aul_system *sys) : sys_(sys) {
    if (sys_->deviceOpen) ma_device_stop(&sys_->device);
}

AudioPause::~AudioPause() {
    if (!sys_->deviceOpen) return;
    sys_->callbacks.store(0, std::memory_order_relaxed); /* the pause is not a dropout */
    ma_device_start(&sys_->device);
}
#else
bool openDevice(aul_system *sys) {
    sys->lastError = "built without a device layer, pump aul_render() instead";
    return false;
}
void closeDevice(aul_system *) {}
AudioPause::AudioPause(aul_system *sys) : sys_(sys) {}
AudioPause::~AudioPause() {}
#endif

} // namespace aul

extern "C" void aul_get_health(aul_system *sys, aul_health *out) {
    if (!sys || !out) return;
    *out = aul_health{};
    out->device_open = sys->deviceOpen ? 1 : 0;
#if !defined(AULOS_NO_DEVICE)
    if (sys->deviceOpen) {
        out->device_running = ma_device_is_started(&sys->device) ? 1 : 0;
        out->period_frames = sys->device.playback.internalPeriodSizeInFrames;
    }
#endif
    out->sample_rate       = sys->sampleRate;
    out->callbacks         = sys->callbacks.load(std::memory_order_relaxed);
    out->dropouts          = sys->dropouts.load(std::memory_order_relaxed);
    out->non_finite_blocks = sys->nonFiniteBlocks.load(std::memory_order_relaxed);
    out->restarts          = sys->restarts.load(std::memory_order_relaxed);
    out->stream_underruns  = sys->streams.underruns.load(std::memory_order_relaxed);
}

extern "C" aul_result aul_restart_device(aul_system *sys) {
    if (!sys) return AUL_ERR_INVALID_ARG;
    aul::closeDevice(sys);
    sys->offline = false;
    sys->streams.startWorker();
    /* Samples were resampled to the old rate at load time, so the new device
     * must be opened at the same rate; miniaudio converts if it has to. */
    if (!aul::openDevice(sys)) return AUL_ERR_DEVICE;
    sys->restarts.fetch_add(1, std::memory_order_relaxed);
    return AUL_OK;
}
