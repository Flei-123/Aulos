// SPDX-License-Identifier: MPL-2.0
// voice_say REQUEST.json OUT.wav  - renders one aul_speak request to a file.
#include "aulos_voice.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: voice_say REQUEST.json OUT.wav\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    aul_speech speech;
    char error[256] = {0};
    if (aul_speak(text.str().c_str(), &speech, error, sizeof(error)) != AUL_OK) {
        std::fprintf(stderr, "voice_say: %s\n", error);
        return 1;
    }
    std::ofstream out(argv[2], std::ios::binary);
    auto put = [&out](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out.put((char)((v >> (8 * i)) & 0xFF));
    };
    out << "RIFF";
    put(36 + speech.frames * 2, 4);
    out << "WAVEfmt ";
    put(16, 4); put(1, 2); put(1, 2); put(speech.sample_rate, 4); put(speech.sample_rate * 2, 4);
    put(2, 2); put(16, 2);
    out << "data";
    put(speech.frames * 2, 4);
    for (uint32_t i = 0; i < speech.frames; ++i)
        put((uint32_t)(int32_t)std::lround(speech.samples[i] * 32767.0f), 2);
    std::printf("%s: %.2f s, %u words\n", argv[2], (double)speech.frames / speech.sample_rate, speech.word_count);
    aul_speech_free(&speech);
    return 0;
}
