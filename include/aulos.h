/*
 * Aulos - a small, engine-agnostic game audio middleware runtime.
 *
 * Layer model:
 *   miniaudio   -> device I/O, decoding, resampling  (not written here)
 *   Aulos       -> events, voices, buses, 3D, parameters  (this library)
 *   your game   -> calls aul_play("engine_start") and forgets about it
 *
 * The runtime is data driven: sound behaviour lives in a JSON bank, not in
 * your C++ code. Changing a volume must never require a recompile.
 *
 * Threading contract
 *   - All aul_* functions except aul_render() are safe to call from any
 *     game thread. They never block on the audio thread.
 *   - aul_render() is called by the audio device callback. Call it yourself
 *     only when the system was created with enable_device = 0 (offline
 *     rendering, unit tests, bouncing to file).
 *   - aul_update() must be called once per frame from the game thread. It
 *     recycles finished voices and refreshes the stats snapshot.
 *
 * License: MIT. See LICENSE.
 */
#ifndef AULOS_H
#define AULOS_H

#include <stdint.h>
#include <stddef.h>

#if defined(_WIN32) && defined(AULOS_BUILD_SHARED)
#  define AUL_API __declspec(dllexport)
#elif defined(_WIN32) && defined(AULOS_USE_SHARED)
#  define AUL_API __declspec(dllimport)
#else
#  define AUL_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct aul_system aul_system;

/* Instance handle. Packed as (slot_index + 1) | (generation << 16).
 * Stale handles are harmless: every call validates the generation, so
 * addressing a voice that already finished is a no-op, never a crash. */
typedef uint32_t aul_instance;
#define AUL_INVALID_INSTANCE ((aul_instance)0)

typedef struct aul_vec3 {
    float x, y, z;
} aul_vec3;

typedef enum aul_result {
    AUL_OK                = 0,
    AUL_ERR_INVALID_ARG   = -1,
    AUL_ERR_OUT_OF_MEMORY = -2,
    AUL_ERR_FILE          = -3,
    AUL_ERR_PARSE         = -4,
    AUL_ERR_DEVICE        = -5,
    AUL_ERR_NOT_FOUND     = -6
} aul_result;

typedef struct aul_config {
    uint32_t    sample_rate;   /* 0 -> 48000                                  */
    uint32_t    max_voices;    /* 0 -> 64, hard ceiling 65534                 */
    int         enable_device; /* 0 -> offline only, no audio device is opened*/
    const char *asset_root;    /* prefix prepended to sample paths, may be 0  */
} aul_config;

typedef struct aul_stats {
    uint32_t active_voices;
    uint32_t max_voices;
    uint64_t started;          /* voices successfully started                 */
    uint64_t stolen;           /* voices killed to make room for louder ones  */
    uint64_t dropped;          /* play calls that found no slot at all        */
    uint64_t commands_dropped; /* command ring overflow, should stay 0        */
    float    peak_left;        /* peak of the last rendered block, linear     */
    float    peak_right;
} aul_stats;

/* ---- lifetime ---------------------------------------------------------- */

/* Reading a bank from somewhere that is not the file system.
 *
 * A shipped game is one executable with its assets appended, so "assets/audio/
 * bank.json" is not a path any longer - it is an entry in an archive. Aulos
 * does not want to know what an archive is, so the host hands it one function:
 * give me the bytes of this path. Return 1 and fill out and len on success, 0 on
 * failure. While a bank loads the calls come from several threads, but never two
 * at once. Aulos calls `release` with the same pointer when it is done. Set it
 * to null to go back to fopen/ma_decoder_init_file. */
typedef int  (*aul_read_fn)(const char *path, void **out, size_t *len, void *user);
typedef void (*aul_release_fn)(void *bytes, void *user);
AUL_API void aul_set_reader(aul_system *system, aul_read_fn read,
                            aul_release_fn release, void *user);

AUL_API aul_result aul_create(const aul_config *config, aul_system **out_system);
AUL_API void       aul_destroy(aul_system *sys);

/* A sound made at run time (speech, song) becomes a 2D event of this name on
 * `bus` and plays like any other. A name that exists is kept as it is, so hosts
 * cache by name. The audio thread keeps running; at most AUL_MAX_ADDED_SOUNDS
 * can be added on top of the banks. */
#define AUL_MAX_ADDED_SOUNDS 512
AUL_API aul_result aul_add_sound(aul_system *sys, const char *name, const float *mono,
                                 uint32_t frames, uint32_t sample_rate, const char *bus);

/* Loads a bank (buses + events). Stops everything that is currently playing.
 * Banks are additive: loading a second bank adds its events and buses. */
AUL_API aul_result aul_load_bank(aul_system *sys, const char *path);

/* Human readable reason for the last failure. Never returns NULL. */
AUL_API const char *aul_last_error(aul_system *sys);

/* Call once per game frame. */
AUL_API void aul_update(aul_system *sys);

/* ---- listener ---------------------------------------------------------- */

/* Coordinate convention: right handed, the listener looks down its own
 * -forward axis, right = cross(forward, up) - the OpenGL / Godot convention.
 * A source at +x with forward = (0,0,-1) and up = (0,1,0) is heard on the
 * right. Left handed hosts (Unity: forward = +z) must mirror z on every
 * vector they pass in; bindings/unity/Aulos.cs does that for you. Units are metres:
 * doppler assumes 343 m/s and distances are compared against min/max_distance
 * from the bank. */
AUL_API void aul_set_listener(aul_system *sys, aul_vec3 position, aul_vec3 forward,
                              aul_vec3 up, aul_vec3 velocity);

/* ---- playback ---------------------------------------------------------- */

AUL_API aul_instance aul_play(aul_system *sys, const char *event_name);
AUL_API aul_instance aul_play_3d(aul_system *sys, const char *event_name, aul_vec3 position);

/* Same as aul_play / aul_play_3d, but the voice is routed to bus_name instead
 * of the bus the event declares in the bank. An unknown bus name is not an
 * error: the voice falls back to the event's own bus. This is how a host
 * engine implements "this one shot is UI, everything else is SFX" without
 * duplicating the event in the bank. */
AUL_API aul_instance aul_play_on_bus(aul_system *sys, const char *event_name, const char *bus_name);
AUL_API aul_instance aul_play_3d_on_bus(aul_system *sys, const char *event_name,
                                        aul_vec3 position, const char *bus_name);

AUL_API void aul_stop(aul_system *sys, aul_instance inst, float fade_seconds);
AUL_API void aul_stop_all(aul_system *sys, float fade_seconds);
AUL_API int  aul_is_playing(aul_system *sys, aul_instance inst);

AUL_API void aul_set_position(aul_system *sys, aul_instance inst, aul_vec3 position, aul_vec3 velocity);
AUL_API void aul_set_volume(aul_system *sys, aul_instance inst, float volume);
AUL_API void aul_set_pitch(aul_system *sys, aul_instance inst, float pitch);

/* Named parameter as declared in the bank, e.g. "rpm" or "energy".
 * Unknown names are ignored silently - the sound designer owns that list. */
AUL_API int  aul_set_parameter(aul_system *sys, aul_instance inst, const char *name, float value);

/* How much of a wall is between the voice and the ear, 0..1. It muffles and
 * quietens, gliding over a tenth of a second. */
AUL_API void aul_set_occlusion(aul_system *sys, aul_instance inst, float amount);

/* ---- play with options, switches, mix states ---------------------------- */

typedef struct aul_play_options {
    const char *bus;          /* NULL: the event's own                       */
    int         spatial;      /* use position even for a 2D event            */
    aul_vec3    position;
    float       volume;       /* <= 0 means 1                                */
    float       pitch;        /* <= 0 means 1                                */
    const char *switch_group; /* overrides aul_set_switch for this one start */
    const char *switch_value;
    float       occlusion;
} aul_play_options;

/* Why a start did not happen, or why a running voice was cut. */
typedef enum aul_play_status {
    AUL_PLAY_OK = 0,
    AUL_PLAY_UNKNOWN_EVENT,
    AUL_PLAY_COOLDOWN,
    AUL_PLAY_NO_VOICE,
    AUL_PLAY_NO_STREAM,
    AUL_PLAY_NO_CASE,
    AUL_PLAY_QUEUE_FULL,
    AUL_PLAY_STOLEN,
    AUL_PLAY_INSTANCE_LIMIT
} aul_play_status;

/* One handle stands for every voice the event started (layers, chain steps):
 * stop, volume, pitch, position and parameters apply to all of them. */
AUL_API aul_instance aul_play_ex(aul_system *sys, const char *event_name,
                                 const aul_play_options *options, aul_play_status *out_status);

/* Every voice that plays now stands still, and goes on where it was with
 * paused 0. Voices started in between are heard: a menu has sounds of its own.
 * Voices on except_bus (NULL: none) and the buses below it go on, and so does
 * aul_music_*. A paused voice can still be stopped, moved and changed. */
AUL_API aul_result aul_pause_voices(aul_system *sys, int paused, const char *except_bus);

/* The value switch events of this group follow until it is changed. */
AUL_API void aul_set_switch(aul_system *sys, const char *group, const char *value);

/* Fades a "states" entry of the bank in or out. fade_seconds < 0 uses the
 * bank's own time. Several states can be active; their changes multiply. */
AUL_API aul_result aul_set_state(aul_system *sys, const char *name, int active, float fade_seconds);
AUL_API int        aul_state_active(aul_system *sys, const char *name);

/* ---- what is playing --------------------------------------------------- */

typedef struct aul_voice_info {
    aul_instance instance;
    char         event[64];  /* the sample event, also inside a container */
    char         bus[32];
    float        volume;     /* gain of the voice before its bus          */
    float        pitch;
    float        lowpass_hz;
    float        occlusion;
    int          delayed;    /* not audible yet                           */
    int          spatial;
    uint32_t     priority;
} aul_voice_info;

typedef struct aul_rejection {
    double          seconds; /* rendered time of the refusal */
    char            event[64];
    aul_play_status reason;
} aul_rejection;

/* Both fill at most max entries and return how many; rejections oldest first. */
AUL_API uint32_t    aul_get_voices(aul_system *sys, aul_voice_info *out, uint32_t max);
AUL_API uint32_t    aul_get_rejections(aul_system *sys, aul_rejection *out, uint32_t max);
AUL_API const char *aul_play_status_name(aul_play_status status);

/* ---- buses ------------------------------------------------------------- */

AUL_API void  aul_set_bus_volume(aul_system *sys, const char *bus_name, float volume);
AUL_API float aul_get_bus_volume(aul_system *sys, const char *bus_name);

/* Mute is a separate flag, not volume 0: the fader position survives it.
 * aul_get_bus_volume keeps reporting the set volume while muted. */
AUL_API void aul_set_bus_mute(aul_system *sys, const char *bus_name, int muted);
AUL_API int  aul_get_bus_mute(aul_system *sys, const char *bus_name);

/* Creates the bus if the bank did not declare it (idempotent). parent_name
 * may be NULL (no parent -> straight to the output) and is only applied when
 * the bus is newly created. Returns 1 when the bus exists afterwards. */
AUL_API int aul_ensure_bus(aul_system *sys, const char *bus_name, const char *parent_name);

/* What the mixer actually applies right now: 0 while muted, else the
 * (smoothed) volume. Useful for meters and tests. */
AUL_API float aul_bus_effective_volume(aul_system *sys, const char *bus_name);

/* ---- effects ----------------------------------------------------------- */

/* Replaces the effect chain of a bus. effects_json is an array such as
 *   [{"type":"eq","bands":[{"type":"highpass","freq":40}]},
 *    {"type":"compressor","threshold":-20,"ratio":4,"sidechain":"voice"},
 *    {"type":"reverb","decay":2.8,"mix":1}]
 * Types: eq, compressor, delay, saturation, reverb, convolution. Banks can
 * declare the same under a bus as "effects". "[]" removes the chain. */
AUL_API aul_result aul_set_bus_effects(aul_system *sys, const char *bus_name, const char *effects_json);

/* Adds (or changes) a post fader send; level 0 keeps the route but is silent.
 * In a bank: "sends": [{"to": "hall", "level": 0.3}] under the sending bus. */
AUL_API aul_result aul_set_bus_send(aul_system *sys, const char *bus_name,
                                    const char *target_bus, float level);

/* Changes one number of one effect while it runs. */
AUL_API aul_result aul_set_bus_effect_param(aul_system *sys, const char *bus_name, int effect_index,
                                            const char *param, float value);

/* ---- introspection ----------------------------------------------------- */

AUL_API void aul_get_stats(aul_system *sys, aul_stats *out_stats);
AUL_API int  aul_event_exists(aul_system *sys, const char *event_name);

/* ---- adaptive music ---------------------------------------------------- */

/* A bank's "music" entries: looping layers of one piece, each audible for a
 * range of intensities (0..1). Changes take effect on the next bar line. */
typedef struct aul_music_change {
    uint32_t bar;       /* counted from the start, 0 based                  */
    uint32_t layers;    /* bit i: layer i is audible from this bar on       */
    float    intensity;
    double   seconds;   /* music time of the bar line                       */
} aul_music_change;

AUL_API int        aul_music_exists(aul_system *sys, const char *name);
AUL_API aul_result aul_music_start(aul_system *sys, const char *name, float intensity);
AUL_API void       aul_music_set_intensity(aul_system *sys, float intensity);
/* Plays a one shot of the running set on the next beat or bar. 0 = unknown. */
AUL_API int        aul_music_stinger(aul_system *sys, const char *name);
AUL_API void       aul_music_stop(aul_system *sys, float fade_seconds);
/* Fetches the oldest unread change. Returns 0 when there is none. */
AUL_API int        aul_music_poll(aul_system *sys, aul_music_change *out);

/* ---- health ------------------------------------------------------------ */

/* Silence looks the same whatever caused it; these numbers tell them apart. */
typedef struct aul_health {
    int      device_open;       /* 0 for offline systems                     */
    int      device_running;    /* 0 when the backend stopped on its own     */
    uint32_t sample_rate;
    uint32_t period_frames;
    uint64_t callbacks;         /* must keep growing while the device plays  */
    uint64_t dropouts;          /* callbacks that arrived audibly late       */
    uint64_t non_finite_blocks; /* blocks silenced because of NaN or Inf     */
    uint64_t restarts;
    uint64_t stream_underruns;  /* frames a stream could not deliver in time */
} aul_health;

AUL_API void aul_get_health(aul_system *sys, aul_health *out_health);

/* Closes and reopens the output device, e.g. after it was unplugged. Playing
 * voices keep playing. Also opens a device on a system created without one. */
AUL_API aul_result aul_restart_device(aul_system *sys);

/* ---- rendering --------------------------------------------------------- */

/* Renders interleaved stereo float32. Only call this directly when the
 * system was created with enable_device = 0. */
AUL_API void aul_render(aul_system *sys, float *out_interleaved_stereo, uint32_t frame_count);

/* The master limiter over a finished buffer, for hosts that add the outputs of
 * several systems: each is limited, their sum is not. */
AUL_API void aul_limit(float *stereo, uint32_t frames, uint32_t sample_rate);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* AULOS_H */
