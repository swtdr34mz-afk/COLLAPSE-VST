/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The panel. (Work in progress: the alien console, see HANDOFF.md; until then the host's own knobs.) */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
class CollapseProcessor;
juce::AudioProcessorEditor *makeCollapseEditor(CollapseProcessor &p);
