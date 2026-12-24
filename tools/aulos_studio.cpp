// SPDX-License-Identifier: MPL-2.0
// Command line front end: aulos_studio <command> [params.json | '{...}']
#include "aulos_studio.h"

#include <cstdio>
#include <cstring>
#include <string>

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <command|help> ['{json}' | params.json]\n", argv[0]);
        return 2;
    }
    std::string params = argc > 2 ? argv[2] : "{}";
    if (!params.empty() && params[0] != '{') {
        FILE *f = std::fopen(params.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "cannot read %s\n", params.c_str()); return 2; }
        params.clear();
        char chunk[4096];
        for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, f)) > 0;) params.append(chunk, n);
        std::fclose(f);
    }
    char *reply = aul_studio_run(argv[1], params.c_str());
    if (!reply) return 1;
    std::puts(reply);
    const bool ok = std::strncmp(reply, "{\"ok\":true", 10) == 0;
    aul_studio_free(reply);
    return ok ? 0 : 1;
}
