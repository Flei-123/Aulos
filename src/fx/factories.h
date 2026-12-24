// SPDX-License-Identifier: MPL-2.0
// Constructors of the individual effects, listed once in registry.cpp.
#ifndef AUL_FX_FACTORIES_H
#define AUL_FX_FACTORIES_H

#include "effect.h"

namespace aul::fx {

using Factory = std::unique_ptr<Effect> (*)(const auljson::Value &spec, const Context &context,
                                            std::string &error);

std::unique_ptr<Effect> makeEq(const auljson::Value &, const Context &, std::string &);
std::unique_ptr<Effect> makeCompressor(const auljson::Value &, const Context &, std::string &);
std::unique_ptr<Effect> makeDelay(const auljson::Value &, const Context &, std::string &);
std::unique_ptr<Effect> makeSaturation(const auljson::Value &, const Context &, std::string &);
std::unique_ptr<Effect> makeReverb(const auljson::Value &, const Context &, std::string &);
std::unique_ptr<Effect> makeConvolution(const auljson::Value &, const Context &, std::string &);

} // namespace aul::fx

#endif
