// SPDX-License-Identifier: MPL-2.0
// Stems of a looping piece -> adaptive music set of a game bank.
#ifndef AUL_STUDIO_SCORE_GAME_SET_H
#define AUL_STUDIO_SCORE_GAME_SET_H

#include "core/json.h"
#include "score.h"
#include "studio/clip.h"

#include <string>
#include <vector>

namespace aul::studio {

/* `spec`: {"name":"chase","layers":[{"tracks":["pad"],"from":0,"to":1}],
 * "fade_beats":2,"stingers":[{"name":"hit","file":"sfx/hit.wav","quantize":"beat"}]}
 * Writes <bank folder>/music/<name>/layer<i>.wav and the bank entry. */
bool writeGameSet(const Score &score, const std::vector<Clip> &stems, const auljson::Value &spec,
                  const std::string &bankPath, std::string &report, std::string &error);

} // namespace aul::studio

#endif
