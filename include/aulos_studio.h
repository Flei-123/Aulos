/*
 * Aulos studio - offline sound and music making: sampled and synthesised
 * instruments, a compact score format, sound effect recipes and measurements.
 *
 * One entry point, JSON in and JSON out, so that a command line, an MCP server
 * or a game editor can forward calls without knowing any of them:
 *
 *   char *reply = aul_studio_run("music.build",
 *       "{\"score\":\"theme.score\",\"out\":\"theme.wav\"}");
 *   ... {"ok":true,"data":{...}} or {"ok":false,"error":"line 3: ..."}
 *   aul_studio_free(reply);
 *
 * Commands and their parameters: see docs/STUDIO.md or command "help".
 * Never call this from the audio thread: it allocates and reads files.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef AULOS_STUDIO_H
#define AULOS_STUDIO_H

#include "aulos.h"

#ifdef __cplusplus
extern "C" {
#endif

AUL_API char *aul_studio_run(const char *command, const char *params_json);
AUL_API void  aul_studio_free(char *reply);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* AULOS_STUDIO_H */
