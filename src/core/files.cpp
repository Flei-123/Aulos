// SPDX-License-Identifier: MPL-2.0
#include "files.h"

#include "miniaudio_config.h"

#include <cmath>
#include <cstdio>

namespace aul {

bool FileSource::readAll(const std::string &path, std::vector<uint8_t> &out) const {
    out.clear();
    if (read) {
        void *bytes = nullptr;
        size_t len = 0;
        if (!read(path.c_str(), &bytes, &len, user) || !bytes) return false;
        out.assign((const uint8_t *)bytes, (const uint8_t *)bytes + len);
        if (release) release(bytes, user);
        return true;
    }
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    /* on the heap: the whole stack of a WebAssembly build is 64 KB */
    std::vector<uint8_t> chunk(64 * 1024);
    size_t got;
    while ((got = std::fread(chunk.data(), 1, chunk.size(), file)) > 0)
        out.insert(out.end(), chunk.begin(), chunk.begin() + (ptrdiff_t)got);
    std::fclose(file);
    return true;
}

bool decodeAudio(const std::vector<uint8_t> &bytes, uint32_t sampleRate,
                 std::vector<float> &data, uint32_t &channels) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, sampleRate);
    ma_decoder decoder;
    if (bytes.empty() || ma_decoder_init_memory(bytes.data(), bytes.size(), &cfg, &decoder) != MA_SUCCESS)
        return false;
    channels = decoder.outputChannels;
    data.clear();
    const ma_uint64 chunk = 4096;
    std::vector<float> temp(chunk * (channels ? channels : 1));
    while (channels) {
        ma_uint64 got = 0;
        if (ma_decoder_read_pcm_frames(&decoder, temp.data(), chunk, &got) != MA_SUCCESS) break;
        data.insert(data.end(), temp.begin(), temp.begin() + (size_t)(got * channels));
        if (got < chunk) break;
    }
    ma_decoder_uninit(&decoder);
    for (float &v : data)
        if (!std::isfinite(v)) v = 0.0f;
    return channels != 0 && !data.empty();
}

uint32_t sourceRate(const std::vector<uint8_t> &bytes) {
    ma_decoder decoder;
    if (bytes.empty() || ma_decoder_init_memory(bytes.data(), bytes.size(), nullptr, &decoder) != MA_SUCCESS)
        return 0;
    const uint32_t rate = decoder.outputSampleRate;
    ma_decoder_uninit(&decoder);
    return rate;
}

std::string joinPath(const std::string &root, const std::string &path) {
    if (root.empty() || (!path.empty() && path[0] == '/')) return path;
    return root.back() == '/' ? root + path : root + "/" + path;
}

} // namespace aul
