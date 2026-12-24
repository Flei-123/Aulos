// SPDX-License-Identifier: MPL-2.0
// Streamed events sound exactly like decoded ones, from disk and from memory.
#include "aulos.h"
#include "harness.h"
#include "stream/stream.h"

#include <cstdlib>
#include <cstring>

using harness::check;

static int readFromMemory(const char *path, void **out, size_t *len, void *user) {
    ++*(int *)user;
    FILE *f = std::fopen(path, "rb");
    if (!f) return 0;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    void *bytes = std::malloc((size_t)size);
    *len = std::fread(bytes, 1, (size_t)size, f);
    std::fclose(f);
    *out = bytes;
    return 1;
}

static void releaseMemory(void *bytes, void *) { std::free(bytes); }

/* 4 s of a slow ramp, longer than the stream ring */
static void writeFiles(const std::string &dir) {
    std::vector<float> data(48000 * 4 * 2);
    for (size_t i = 0; i < data.size(); ++i) data[i] = 0.4f * std::sin((float)(i / 2) * 0.013f);
    harness::writeWav(dir + "/long.wav", data, 2, 48000);
    FILE *bank = std::fopen((dir + "/bank.json").c_str(), "wb");
    std::fputs("{\"events\":["
               "{\"name\":\"memory\",\"sample\":\"long.wav\"},"
               "{\"name\":\"stream\",\"sample\":\"long.wav\",\"stream\":true},"
               "{\"name\":\"loop\",\"sample\":\"long.wav\",\"stream\":true,\"loop\":true}]}", bank);
    std::fclose(bank);
}

static std::vector<float> play(const std::string &dir, const char *event, int seconds, bool archive,
                               int *reads, aul_health *health) {
    aul_config config = {48000, 32, 0, dir.c_str()};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    if (archive) aul_set_reader(sys, readFromMemory, releaseMemory, reads);
    if (aul_load_bank(sys, (dir + "/bank.json").c_str()) != AUL_OK) std::printf("%s\n", aul_last_error(sys));
    aul_play(sys, event);
    std::vector<float> out((size_t)48000 * seconds * 2);
    for (int at = 0; at < 48000 * seconds; at += 800) {
        aul_render(sys, &out[(size_t)at * 2], 800);
        aul_update(sys);
    }
    if (health) aul_get_health(sys, health);
    aul_destroy(sys);
    return out;
}

static void slots(const std::string &dir) {
    aul_config config = {48000, 32, 0, dir.c_str()};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    aul_load_bank(sys, (dir + "/bank.json").c_str());
    int started = 0;
    for (int i = 0; i < aul::StreamPool::kSlots + 2; ++i) started += aul_play(sys, "stream") != 0;
    check("plays beyond the stream slots are refused", started == aul::StreamPool::kSlots,
          std::to_string(started));
    float out[512];
    aul_stop_all(sys, 0.0f);
    aul_render(sys, out, 256);
    aul_render(sys, out, 256);
    aul_update(sys);
    check("stopping frees the stream slots", aul_play(sys, "stream") != 0);
    aul_destroy(sys);
}

int main() {
    char dir[] = "/tmp/aulos-stream-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    writeFiles(dir);

    aul_health health;
    const std::vector<float> memory = play(dir, "memory", 5, false, nullptr, nullptr);
    const std::vector<float> disk = play(dir, "stream", 5, false, nullptr, &health);
    check("streamed from disk equals decoded, bit for bit",
          std::memcmp(memory.data(), disk.data(), memory.size() * sizeof(float)) == 0);
    check("no underruns", health.stream_underruns == 0);

    int reads = 0;
    const std::vector<float> archive = play(dir, "stream", 5, true, &reads, nullptr);
    check("streamed from an archive reader equals decoded",
          std::memcmp(memory.data(), archive.data(), memory.size() * sizeof(float)) == 0);
    check("the archive reader was used", reads >= 2);

    const std::vector<float> loop = play(dir, "loop", 9, false, nullptr, nullptr);
    check("a looping stream starts over seamlessly",
          std::fabs(loop[(size_t)(48000 * 4 + 1000) * 2] - loop[1000 * 2]) < 1e-4f &&
          std::fabs(loop[(size_t)(48000 * 8 + 1000) * 2] - loop[1000 * 2]) < 1e-4f);
    slots(dir);

    std::remove((std::string(dir) + "/long.wav").c_str());
    std::remove((std::string(dir) + "/bank.json").c_str());
    std::remove(dir);
    return harness::report();
}
