// SPDX-License-Identifier: MPL-2.0
// Audio thread: applying what the game threads posted.
#include "system.h"

namespace aul {

void stateCommand(aul_system *sys, const Command &cmd);

namespace {

void stopVoice(aul_system *sys, uint32_t slot, Voice &v, float fadeSeconds) {
    /* a sound that has not begun or stands still has nothing to fade */
    if (fadeSeconds <= 0.0f || v.delayFrames > 0 || v.paused) {
        endVoice(sys, slot, v);
    } else {
        v.stopping = true;
        v.fadeDelta = -1.0f / (fadeSeconds * (float)sys->sampleRate);
    }
}

void startVoice(aul_system *sys, const Command &cmd) {
    /* A start on an already playing slot is a steal: just overwrite. No
     * reclaim is pushed for the old voice, so the slot stays owned. */
    Voice &v = sys->voices[cmd.slot];
    if (v.playing && v.stream >= 0) sys->streams.release(v.stream);
    v = Voice();
    v.stream     = cmd.stream;
    v.playing    = true;
    v.generation = cmd.generation;
    v.eventId    = cmd.a;
    v.sampleId   = cmd.b;
    v.baseVolume = cmd.f0;
    v.basePitch  = cmd.f1;
    v.userVolume = cmd.userVolume;
    v.userPitch  = cmd.userPitch;
    v.cursor     = cmd.cursor;
    v.delayFrames = cmd.delayFrames;
    v.occlusion = v.occlusionTarget = cmd.occlusion;
    v.position   = Vec3{cmd.px, cmd.py, cmd.pz};
    v.velocity   = Vec3{cmd.vx, cmd.vy, cmd.vz};

    const EventDef &def = sys->events[(size_t)cmd.a];
    v.bus     = (cmd.busOverride >= 0 && (size_t)cmd.busOverride < sys->mix.buses.size())
                ? cmd.busOverride : def.bus;
    v.loop    = def.loop;
    v.spatial = def.spatial;
    if (def.fadeIn > 0.0f) {
        v.fade = 0.0f;
        v.fadeDelta = 1.0f / (def.fadeIn * (float)sys->sampleRate);
    }
    for (size_t p = 0; p < def.params.size() && p < kMaxParams; ++p)
        v.paramValues[p] = def.params[p].defaultValue;
}

bool belongsTo(const aul_system *sys, int bus, int ancestor) {
    /* bounded: a bank may declare parents in a loop */
    for (size_t hops = 0; bus >= 0 && hops <= sys->mix.buses.size(); ++hops) {
        if (bus == ancestor) return true;
        bus = sys->mix.buses[(size_t)bus]->parent;
    }
    return false;
}

void pauseVoices(aul_system *sys, bool on, int exemptBus) {
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        Voice &v = sys->voices[i];
        if (!v.playing) continue;
        if (!on) v.parked = false;
        else if (exemptBus >= 0 && belongsTo(sys, v.bus, exemptBus)) continue;
        v.paused = on;
    }
}

void voiceCommand(aul_system *sys, const Command &cmd) {
    Voice &v = sys->voices[cmd.slot];
    if (!v.playing || v.generation != cmd.generation) return;
    switch (cmd.type) {
        case CMD_STOP: stopVoice(sys, cmd.slot, v, cmd.f0); break;
        case CMD_SET_POSITION:
            v.position = Vec3{cmd.px, cmd.py, cmd.pz};
            v.velocity = Vec3{cmd.vx, cmd.vy, cmd.vz};
            break;
        case CMD_SET_VOLUME: v.userVolume = cmd.f0; break;
        case CMD_SET_PITCH:  v.userPitch = cmd.f0; break;
        case CMD_SET_OCCLUSION: v.occlusionTarget = cmd.f0; break;
        case CMD_SET_PARAM:
            if (cmd.a >= 0 && cmd.a < (int)kMaxParams) v.paramValues[cmd.a] = cmd.f0;
            break;
        default: break;
    }
}

} // namespace

void processCommands(aul_system *sys) {
    Command cmd;
    while (sys->commands.pop(cmd)) {
        if (cmd.type == CMD_STOP_ALL) {
            for (uint32_t i = 0; i < sys->maxVoices; ++i)
                if (sys->voices[i].playing) stopVoice(sys, i, sys->voices[i], cmd.f0);
        } else if (cmd.type == CMD_SET_EFFECT) {
            sys->mix.buses[cmd.slot]->effects[(size_t)cmd.a]->set(cmd.b, cmd.f0);
        } else if (cmd.type == CMD_PAUSE_VOICES) {
            pauseVoices(sys, cmd.b != 0, cmd.a);
        } else if (cmd.type == CMD_STATE) {
            stateCommand(sys, cmd);
        } else if (cmd.type >= CMD_MUSIC_INTENSITY) {
            musicCommand(sys, cmd);
        } else if (cmd.slot >= sys->maxVoices) {
            continue;
        } else if (cmd.type == CMD_START) {
            startVoice(sys, cmd);
        } else {
            voiceCommand(sys, cmd);
        }
    }
}

} // namespace aul
