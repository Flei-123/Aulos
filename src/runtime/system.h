// SPDX-License-Identifier: MPL-2.0
// The runtime state behind aul_system*.
#ifndef AUL_RUNTIME_SYSTEM_H
#define AUL_RUNTIME_SYSTEM_H

#include "aulos.h"

#include "bank/bank_types.h"
#include "bus.h"
#include "core/files.h"
#include "core/miniaudio_config.h"
#include "limiter.h"
#include "music/music.h"
#include "rings.h"
#include "state.h"
#include "stream/stream.h"
#include "voice.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct aul_system {
    uint32_t sampleRate = 48000;
    uint32_t maxVoices  = 64;
    std::string assetRoot;
    aul::FileSource files;
    std::string lastError = "no error";

    /* bank */
    std::vector<aul::Sample>   samples;
    std::unordered_map<std::string, int> sampleIndex;
    std::vector<aul::EventDef> events;
    std::unordered_map<std::string, int> eventIndex;
    std::vector<aul::StreamSource> streamSources;
    std::unordered_map<std::string, int> streamIndex;
    aul::BusGraph mix;
    aul::StreamPool streams;
    std::vector<aul::StateDef> states;
    std::vector<aul::StateMix> stateMix; /* parallel to states */

    /* adaptive music; the player belongs to the audio thread */
    std::vector<aul::MusicSet> musicSets;
    aul::MusicPlayer music;
    int musicCurrent = -1; /* game threads' copy of music.set */
    aul::Ring<aul_music_change> musicChanges{256};

    /* voices */
    std::unique_ptr<aul::VoiceShared[]> shared;
    std::unique_ptr<aul::Voice[]>       voices;
    std::unique_ptr<aul::VoiceMonitor[]> monitors;

    /* allocation, game threads only */
    std::mutex             allocMutex;
    std::vector<uint32_t>  freeList;
    uint64_t               sequenceCounter = 1;
    uint32_t               rngState = 0x1234567u;
    std::vector<aul::EventState> eventState;
    std::unordered_map<std::string, std::string> switches;
    std::deque<aul_rejection> rejections;
    std::atomic<uint64_t> frameClock{0}; /* frames rendered, the clock of cooldowns */

    static constexpr size_t kRingSize = 4096;
    aul::CommandRing        commands{kRingSize};
    aul::Ring<aul::Reclaim> reclaims{kRingSize};

    /* listener, written by game thread, read by audio thread */
    std::atomic<float> lx{0}, ly{0}, lz{0};
    std::atomic<float> fx{0}, fy{0}, fz{-1};
    std::atomic<float> ux{0}, uy{1}, uz{0};
    std::atomic<float> lvx{0}, lvy{0}, lvz{0};

    /* stats */
    std::atomic<uint64_t> statStarted{0};
    std::atomic<uint64_t> statStolen{0};
    std::atomic<uint64_t> statDropped{0};
    std::atomic<uint64_t> statCmdDropped{0};
    std::atomic<uint32_t> statActive{0};
    std::atomic<float>    statPeakL{0};
    std::atomic<float>    statPeakR{0};
    aul::MasterLimiter    limiter; /* audio thread only */

    /* device and health */
#if !defined(AULOS_NO_DEVICE)
    ma_device device{};
#endif
    bool deviceOpen = false;
    bool offline = false; /* no worker thread may exist: render() decodes */
    std::atomic<uint64_t> callbacks{0};
    std::atomic<uint64_t> dropouts{0};
    std::atomic<uint64_t> nonFiniteBlocks{0};
    std::atomic<uint64_t> restarts{0};
    std::chrono::steady_clock::time_point lastCallback{}; /* audio thread only */
};

namespace aul {

void advanceStates(aul_system *sys, uint32_t frames);
void processCommands(aul_system *sys);
void renderVoices(aul_system *sys, uint32_t frames, uint32_t &activeCount);

bool openDevice(aul_system *sys);
/* Ends a live voice on the audio thread and hands its slot back. */
void endVoice(aul_system *sys, uint32_t slot, Voice &v);
void closeDevice(aul_system *sys);

/* Makes room so aul_add_sound never moves the tables the audio thread reads.
 * Call while no audio runs (create, bank load). */
void reserveAddedSounds(aul_system *sys);

/* Parks the audio thread for as long as it lives, so tables it reads can be
 * rewritten. A no-op for offline systems. */
class AudioPause {
public:
    explicit AudioPause(aul_system *sys);
    ~AudioPause();
    AudioPause(const AudioPause &) = delete;
    AudioPause &operator=(const AudioPause &) = delete;

private:
    aul_system *sys_;
};

} // namespace aul

#endif
