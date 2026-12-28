// SPDX-License-Identifier: MPL-2.0
#include "system.h"

#include <new>

extern "C" aul_result aul_create(const aul_config *config, aul_system **outSystem) {
    if (!outSystem) return AUL_ERR_INVALID_ARG;
    *outSystem = nullptr;

    aul_system *sys = new (std::nothrow) aul_system();
    if (!sys) return AUL_ERR_OUT_OF_MEMORY;

    sys->sampleRate = (config && config->sample_rate) ? config->sample_rate : 48000;
    sys->maxVoices  = (config && config->max_voices)  ? config->max_voices  : 64;
    if (sys->maxVoices > 65534) sys->maxVoices = 65534;
    if (config && config->asset_root) sys->assetRoot = config->asset_root;

    sys->shared.reset(new (std::nothrow) aul::VoiceShared[sys->maxVoices]);
    sys->voices.reset(new (std::nothrow) aul::Voice[sys->maxVoices]);
    sys->monitors.reset(new (std::nothrow) aul::VoiceMonitor[sys->maxVoices]);
    if (!sys->shared || !sys->voices || !sys->monitors) {
        delete sys;
        return AUL_ERR_OUT_OF_MEMORY;
    }

    sys->freeList.reserve(sys->maxVoices);
    for (uint32_t i = 0; i < sys->maxVoices; ++i)
        sys->freeList.push_back(sys->maxVoices - 1 - i);

    /* every bank gets a master bus even if it does not declare one */
    sys->mix.findOrCreate("master");
    sys->mix.rebuildOrder();

    aul::reserveAddedSounds(sys);
    sys->offline = !(config && config->enable_device);
    if (!sys->offline && !aul::openDevice(sys)) {
        delete sys;
        return AUL_ERR_DEVICE;
    }

    *outSystem = sys;
    return AUL_OK;
}

extern "C" void aul_destroy(aul_system *sys) {
    if (!sys) return;
    aul::closeDevice(sys);
    delete sys;
}

extern "C" void aul_set_reader(aul_system *sys, aul_read_fn read,
                               aul_release_fn release, void *user) {
    if (!sys) return;
    sys->files = aul::FileSource{read, release, user};
}

extern "C" const char *aul_last_error(aul_system *sys) {
    return sys ? sys->lastError.c_str() : "system is null";
}
