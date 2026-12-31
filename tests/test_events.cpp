// SPDX-License-Identifier: MPL-2.0
// What a bank can declare about an event, measured on the offline mix.
#include "event_fixture.h"

#include <atomic>
#include <set>

using namespace fixture;

namespace {

const char *const kBank = R"({
  "buses": [{"name": "master"}, {"name": "sfx", "parent": "master"}, {"name": "music", "parent": "master"}],
  "events": [
    {"name": "variants", "bus": "sfx", "samples": ["a.wav", "b.wav", "c.wav"]},
    {"name": "bark", "bus": "sfx", "sample": "a.wav", "cooldown": 0.5},
    {"name": "late", "bus": "sfx", "sample": "a.wav", "delay": 0.1},
    {"name": "soft", "bus": "sfx", "sample": "long.wav", "fade_in": 0.2},
    {"name": "middle", "bus": "sfx", "sample": "ramp.wav", "random_start": 0.8},
    {"name": "rise", "bus": "sfx", "sample": "ramp.wav"},
    {"name": "step.snow", "bus": "sfx", "sample": "a.wav"},
    {"name": "step.wood", "bus": "sfx", "sample": "b.wav"},
    {"name": "step", "switch": {"group": "surface", "default": "snow",
                                 "cases": {"snow": "step.snow", "wood": "step.wood"}}},
    {"name": "both", "layers": ["step.snow", "step.wood"], "max_instances": 1},
    {"name": "then", "chain": ["step.snow", "step.wood"]},
    {"name": "tone", "bus": "sfx", "sample": "tone.wav", "loop": true},
    {"name": "bed", "bus": "music", "sample": "long.wav", "loop": true,
     "parameters": [{"name": "rpm", "target": "pitch", "curve": [[0, 1], [1, 2]]}]}
  ],
  "states": [{"name": "pause", "fade": 0.1, "buses": {"sfx": {"volume": 0.25, "lowpass": 500}}}]
})";

void writeSamples() {
    files()["a.wav"] = wav(constant(0.1f, 0.1));
    files()["b.wav"] = wav(constant(0.2f, 0.1));
    files()["c.wav"] = wav(constant(0.3f, 0.1));
    files()["long.wav"] = wav(constant(0.5f, 1.0));
    files()["tone.wav"] = wav(tone(0.5f, 4000.0, 1.0));
    std::vector<float> ramp = constant(0.0f, 1.0);
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = 0.8f * (float)i / (float)ramp.size();
    files()["ramp.wav"] = wav(ramp);
}

/* mono voices are panned to the centre: -3 dB */
float centre(float level) { return level * 0.70710678f; }
bool near(float got, float want, float tolerance = 0.004f) { return std::fabs(got - want) <= tolerance; }

float playOnce(aul_system *sys, const char *event) {
    aul_play(sys, event);
    return peak(render(sys, 0.15));
}

void variants(Score &s, aul_system *sys) {
    float last = 0.0f;
    int repeats = 0;
    std::set<int> heard;
    for (int i = 0; i < 200; ++i) {
        const float now = playOnce(sys, "variants");
        repeats += near(now, last) ? 1 : 0;
        heard.insert((int)std::lround(now * 100));
        last = now;
    }
    s.check("200 starts never repeat a variant", repeats == 0, std::to_string(repeats));
    s.check("every variant is still used", heard.size() == 3);
}

void timing(Score &s, aul_system *sys) {
    aul_play_status status;
    aul_play_ex(sys, "bark", nullptr, &status);
    render(sys, 0.2);
    aul_play_ex(sys, "bark", nullptr, &status);
    s.check("cooldown refuses the second start", status == AUL_PLAY_COOLDOWN, aul_play_status_name(status));
    render(sys, 0.4);
    aul_play_ex(sys, "bark", nullptr, &status);
    s.check("and allows it afterwards", status == AUL_PLAY_OK);
    render(sys, 0.2);

    aul_play(sys, "late");
    const std::vector<float> late = render(sys, 0.3);
    s.check("delay: silent first", peak(late, 0.0, 0.099) == 0.0f);
    s.check("delay: audible after 100 ms", near(peak(late, 0.101, 0.19), centre(0.1f)));

    aul_play(sys, "soft");
    const std::vector<float> soft = render(sys, 1.2);
    s.check("fade_in starts quiet", peak(soft, 0.0, 0.02) < 0.05f, std::to_string(peak(soft, 0.0, 0.02)));
    s.check("fade_in ends at full level", near(peak(soft, 0.3, 0.9), centre(0.5f)));

    std::set<int> starts;
    for (int i = 0; i < 8; ++i) {
        aul_play(sys, "middle");
        starts.insert((int)(render(sys, 1.1)[0] * 1000));
    }
    s.check("random_start begins at different places", starts.size() >= 6, std::to_string(starts.size()));
}

void containers(Score &s, aul_system *sys) {
    s.check("switch takes its default", near(playOnce(sys, "step"), centre(0.1f)));
    aul_play_options options = {};
    options.switch_group = "surface";
    options.switch_value = "wood";
    aul_play_ex(sys, "step", &options, nullptr);
    s.check("switch follows the value of one start", near(peak(render(sys, 0.15)), centre(0.2f)));
    aul_set_switch(sys, "surface", "wood");
    s.check("switch follows the global value", near(playOnce(sys, "step"), centre(0.2f)));
    aul_set_switch(sys, "surface", "snow");

    s.check("layers sound together", near(playOnce(sys, "both"), centre(0.3f)));
    aul_play(sys, "then");
    const std::vector<float> chain = render(sys, 0.3);
    s.check("chain: first step alone", near(peak(chain, 0.0, 0.099), centre(0.1f)));
    s.check("chain: second step follows", near(peak(chain, 0.101, 0.199), centre(0.2f)));

    const aul_instance first = aul_play(sys, "both");
    const aul_instance second = aul_play(sys, "both");
    render(sys, 0.02);
    s.check("max_instances counts a whole container once",
            !aul_is_playing(sys, first) && aul_is_playing(sys, second));
    aul_stop(sys, second, 0.0f);
    s.check("stopping the handle stops every layer", peak(render(sys, 0.1), 0.01) == 0.0f);
}

void mixing(Score &s, aul_system *sys) {
    const aul_instance tone = aul_play(sys, "tone");
    const float open = peak(render(sys, 0.3), 0.1);
    aul_set_state(sys, "pause", 1, -1.0f);
    const float paused = peak(render(sys, 0.5), 0.3);
    s.check("a state ducks and muffles its bus", paused < open * 0.05f, std::to_string(paused / open));
    aul_set_state(sys, "pause", 0, -1.0f);
    s.check("and gives the bus back", near(peak(render(sys, 0.5), 0.3), open, 0.01f));

    aul_set_occlusion(sys, tone, 1.0f);
    const float walled = peak(render(sys, 1.0), 0.8);
    s.check("occlusion is far duller than open", walled < open * 0.1f, std::to_string(walled / open));
    aul_stop(sys, tone, 0.0f);
    render(sys, 0.05);
}

void pausing(Score &s, aul_system *sys) {
    /* ramp.wav rises by 0.8 a second: its level tells where in the sound we are */
    const aul_instance ramp = aul_play(sys, "rise");
    const float before = peak(render(sys, 0.3));
    aul_pause_voices(sys, 1, nullptr);
    render(sys, 0.05);
    const float held = peak(render(sys, 2.0));
    s.check("a paused sound is silent", held == 0.0f, std::to_string(held));
    s.check("and still belongs to its handle", aul_is_playing(sys, ramp) == 1);
    s.check("what starts during the pause is heard", near(playOnce(sys, "step.snow"), centre(0.1f)));
    aul_pause_voices(sys, 0, nullptr);
    const float after = peak(render(sys, 0.02));
    s.check("it goes on where it stopped", after >= before && after < before + 0.03f,
            std::to_string(before) + " -> " + std::to_string(after));

    aul_pause_voices(sys, 1, nullptr);
    aul_stop(sys, ramp, 0.5f);
    render(sys, 0.05);
    s.check("a paused sound can be stopped", aul_is_playing(sys, ramp) == 0);
    aul_pause_voices(sys, 0, nullptr);

    const aul_instance bed = aul_play(sys, "bed"), tone = aul_play(sys, "tone");
    render(sys, 0.05);
    s.check("the exempt bus has to exist", aul_pause_voices(sys, 1, "nope") == AUL_ERR_NOT_FOUND);
    aul_pause_voices(sys, 1, "music");
    render(sys, 0.05);
    s.check("the exempt bus goes on, alone", near(peak(render(sys, 0.2)), centre(0.5f)));
    aul_pause_voices(sys, 0, nullptr);
    aul_stop(sys, bed, 0.0f);
    aul_stop(sys, tone, 0.0f);
    render(sys, 0.05);
}

void introspection(Score &s, aul_system *sys) {
    const aul_instance bed = aul_play(sys, "bed");
    s.check("a known parameter is taken", aul_set_parameter(sys, bed, "rpm", 1.0f) == 1);
    s.check("an unknown one says so", aul_set_parameter(sys, bed, "rmp", 1.0f) == 0);
    render(sys, 0.05);
    aul_voice_info info[4];
    const uint32_t count = aul_get_voices(sys, info, 4);
    s.check("the voice list names event and bus",
            count == 1 && std::string(info[0].event) == "bed" && std::string(info[0].bus) == "music");
    s.check("and shows the pitch in effect", count == 1 && near(info[0].pitch, 2.0f));
    aul_play(sys, "nothing");
    aul_rejection why[32];
    const uint32_t n = aul_get_rejections(sys, why, 32);
    s.check("a refused start has a reason",
            n > 0 && why[n - 1].reason == AUL_PLAY_UNKNOWN_EVENT && std::string(why[n - 1].event) == "nothing");
}

void strict(Score &s) {
    const struct { const char *what, *bank, *mention; } cases[] = {
        {"unknown event key", R"({"events":[{"name":"x","sample":"a.wav","volme":1}]})", "volme"},
        {"unknown parameter target",
         R"({"events":[{"name":"x","sample":"a.wav","parameters":[{"name":"p","target":"pich","curve":[[0,1]]}]}]})",
         "pich"},
        {"unknown child event", R"({"events":[{"name":"x","layers":["gone"]}]})", "gone"},
        {"events in a circle", R"({"events":[{"name":"x","layers":["x"]}]})", "x"},
        {"unknown bus in a state",
         R"({"events":[],"states":[{"name":"s","buses":{"nope":{"volume":0}}}]})", "nope"},
        {"unknown root key", R"({"events":[],"evnts":[]})", "evnts"},
    };
    for (const auto &c : cases) {
        std::string error;
        aul_system *sys = open(c.bank, &error);
        s.check(c.what, !sys && error.find(c.mention) != std::string::npos, error);
        if (sys) aul_destroy(sys);
    }
}

/* Many samples decode side by side: each event keeps its own one, the reader is never entered twice. */
void manySamples(Score &s) {
    static std::atomic<int> inside, most, reads;
    inside = most = reads = 0;
    const int count = 200;
    std::string bank = R"({"events":[)";
    for (int i = 0; i < count; ++i) {
        const std::string n = std::to_string(i);
        files()["many" + n + ".wav"] = wav(constant(0.004f * (float)(i + 1), 0.05));
        bank += (i ? "," : "") + (R"({"name":"many)" + n) + R"(","samples":["many)" + n + R"(.wav","many)" + n + R"(.wav"]})";
    }
    files()["many.json"] = bank + "]}";
    aul_config config = {kRate, 32, 0, nullptr};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    aul_set_reader(sys, [](const char *path, void **out, size_t *len, void *user) {
        if (++inside > most) most = (int)inside;
        ++reads;
        const int found = readFile(path, out, len, user);
        --inside;
        return found;
    }, releaseFile, nullptr);
    const bool loaded = aul_load_bank(sys, "many.json") == AUL_OK;
    s.check("two hundred samples load", loaded, aul_last_error(sys));
    s.check("each is read once, one at a time", reads == count + 1 && most == 1, std::to_string((int)reads));
    int right = 0;
    for (int i = 0; loaded && i < count; ++i) {
        aul_play(sys, ("many" + std::to_string(i)).c_str());
        const float top = peak(render(sys, 0.02));
        aul_stop_all(sys, 0.0f);
        render(sys, 0.06);
        const float level = 0.004f * (float)(i + 1) * std::sqrt(0.5f); /* a mono sample in the middle */
        right += std::fabs(top - level) < 0.001f;
    }
    s.check("each event plays its own sample", right == count, std::to_string(right));
    files()["many.json"] = bank + R"(,{"name":"gone","sample":"gone.wav"}]})";
    const bool refused = aul_load_bank(sys, "many.json") == AUL_ERR_FILE;
    s.check("a missing sample is still named", refused && std::string(aul_last_error(sys)).find("gone.wav") != std::string::npos,
            aul_last_error(sys));
    aul_destroy(sys);
}

void limiter(Score &s) {
    std::vector<float> hot(9600, 0.0f);
    for (size_t i = 100; i < hot.size(); ++i) hot[i] = (i % 7 == 0) ? 1.8f : 0.2f;
    aul_limit(hot.data(), 4800, kRate);
    float top = 0.0f;
    for (float x : hot) top = std::fabs(x) > top ? std::fabs(x) : top;
    s.check("the limiter lets nothing above full scale", top <= 1.0f, std::to_string(top));
}

} // namespace

int main() {
    Score score;
    writeSamples();
    std::string error;
    aul_system *sys = open(kBank, &error);
    score.check("the bank loads", sys != nullptr, error);
    if (!sys) return score.finish();
    variants(score, sys);
    timing(score, sys);
    containers(score, sys);
    mixing(score, sys);
    pausing(score, sys);
    introspection(score, sys);
    aul_destroy(sys);
    strict(score);
    manySamples(score);
    limiter(score);
    return score.finish();
}
