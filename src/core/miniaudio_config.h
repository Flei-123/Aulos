// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_CORE_MINIAUDIO_CONFIG_H
#define AUL_CORE_MINIAUDIO_CONFIG_H

#if defined(AULOS_NO_DEVICE)
/* The host renders us itself (WebAudio, an offline bounce, a unit test), so
 * miniaudio's device layer is dead weight. Decoding and resampling stay in. */
#  ifndef MA_NO_DEVICE_IO
#    define MA_NO_DEVICE_IO
#  endif
#endif
#include "miniaudio.h"

#endif
