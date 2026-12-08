/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's sound engine, as one object per plugin instance. The body (core_body.inc) is the FM-1 firmware's engine
 * (engine.c with its bodies, its web and its helpers: the sound that was tuned on the device), its file statics made
 * members, with the plugin's additions: eight instruments (PLATE and STRING), hits at a sample, the host's transport,
 * float output and each instrument on an output of its own. It runs at 44.1 kHz, as on the device (dsp/Resampler.h
 * brings it to the host's rate).
 *
 * Make it value-initialised (std::make_unique<collapse::Core>()): like the device's statics, everything not set
 * starts at zero. Then eng_init() once. All calls from the audio thread. */
#pragma once
#include <cstdint>
#include <cstring>
#include "engine.h"
#include "fm_shim.h"
#include "Oversample.h"

namespace collapse
{
#include "core_consts.inc"

class Core
{
public:
#include "core_body.inc"
};
} // namespace collapse
