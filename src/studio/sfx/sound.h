// SPDX-License-Identifier: MPL-2.0
// Sound effects from recipes, stored into the project's bank.
#ifndef AUL_STUDIO_SOUND_H
#define AUL_STUDIO_SOUND_H

#include <string>
#include <vector>

namespace aul::studio {

struct TemplateParams {
    float size = 1.0f;     /* 0.3 small .. 3 huge */
    float tone = 0.5f;     /* 0 dark .. 1 bright */
    float length = 0.0f;   /* seconds, 0 = the template's own */
    float rpm = 2000.0f;   /* engine */
    std::string surface = "stone"; /* footstep: stone wood gravel grass metal */
};

std::vector<std::string> templateNames();
/* the recipe as JSON, to build as it is or to edit; "" for an unknown name */
std::string templateRecipe(const std::string &name, const TemplateParams &params);

struct SoundRequest {
    std::string recipe;   /* JSON */
    std::string name;     /* event and file name */
    std::string bankPath; /* bank.json to update, "" = only write the file */
    std::string outDir;   /* "" = next to the bank */
    std::string baseDir;  /* for "file" layers */
    unsigned seed = 1;
    int variations = 1;
};

bool buildSound(const SoundRequest &request, std::string &report, std::string &error);

} // namespace aul::studio

#endif
