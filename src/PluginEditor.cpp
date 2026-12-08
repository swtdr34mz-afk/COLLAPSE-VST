/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "PluginEditor.h"
#include "PluginProcessor.h"
juce::AudioProcessorEditor *makeCollapseEditor(CollapseProcessor &p) { return new juce::GenericAudioProcessorEditor(p); }
juce::AudioProcessorEditor *CollapseProcessor::createEditor() { return makeCollapseEditor(*this); }
