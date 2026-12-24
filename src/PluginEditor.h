/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The window: the panel (ui/Panel.h) scaled to the window's size, its shape kept; its size kept with the project and
 * the last size used as the start for a new instance (never larger than the screen; the first time at most 100 % and
 * 70 % of the screen). The ? (the manual, tooltips on or off, section zoom), Cmd/Ctrl-click to type a value. */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "TipsText.h"
#include "ManualText.h"
#include "PluginProcessor.h"
#include "ui/Panel.h"
#include "../common/SwtdPicture.h"

class CollapseEditor : public juce::AudioProcessorEditor
{
public:
    explicit CollapseEditor(CollapseProcessor &);
    void paint(juce::Graphics &) override {}
    void resized() override;
    cui::Panel &getPanel() { return panel; }

private:
    CollapseProcessor &proc;
    cui::Panel panel;
    bool sized = false;
    swtd::Tips tips{this, "collapse-vst", kTips};
    swtd::ValueEntry values{this, tips};
    swtd::HelpButton help{"collapse-vst"};
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
};
