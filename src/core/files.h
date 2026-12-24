// SPDX-License-Identifier: MPL-2.0
// One way to get bytes, whether they sit on disk or in a host archive.
#ifndef AUL_CORE_FILES_H
#define AUL_CORE_FILES_H

#include "aulos.h"

#include <cstdint>
#include <string>
#include <vector>

namespace aul {

struct FileSource {
    aul_read_fn    read = nullptr; /* null -> the file system */
    aul_release_fn release = nullptr;
    void          *user = nullptr;

    bool readAll(const std::string &path, std::vector<uint8_t> &out) const;
};

/* Decodes a whole audio file (wav/flac/mp3) to interleaved float at
 * `sampleRate`, keeping its channel count. Non finite samples become silence. */
bool decodeAudio(const std::vector<uint8_t> &bytes, uint32_t sampleRate,
                 std::vector<float> &data, uint32_t &channels);

/* the sample rate the file was recorded at, 0 when unreadable */
uint32_t sourceRate(const std::vector<uint8_t> &bytes);

std::string joinPath(const std::string &root, const std::string &path);

} // namespace aul

#endif
