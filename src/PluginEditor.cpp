/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "PluginEditor.h"
#include "WindowSize.h"

static constexpr float HELP_X = 0.9704f, HELP_Y = 0.0307f, HELP_D = 0.034f;   /* the ? : top right, right over the ? painted into the hull (covers it) */

CollapseEditor::CollapseEditor(CollapseProcessor &p) : AudioProcessorEditor(p), proc(p), panel(p)
{
    setWantsKeyboardFocus(true);
    addAndMakeVisible(panel);
    const double W = cui::W, H = cui::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double fit = juce::jlimit(0.3, 2.0, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90) / H));
    /* the first time: at most 100 % and 70 % of the screen (a host's own frame around it: FL Studio) */
    const double first = juce::jmin(1.0, 0.7 * area.getWidth() / W, 0.7 * area.getHeight() / H);
    const double kept = (double)proc.uiScale.load();
    setResizable(true, true);
    setResizeLimits((int)(W * 0.3), (int)(H * 0.3), (int)(W * fit), (int)(H * fit));
    if (auto *c = getConstrainer())
        c->setFixedAspectRatio(W / H);
    double s = kept > 0.1 ? kept : winsize::last(first);
    s = juce::jlimit(0.3, fit, s);
    sized = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s));
    help.withManual(kManual, juce::String::fromUTF8("COLLAPSE"));
    addAndMakeVisible(help);
    help.withZoom(true);
    help.place(HELP_X, HELP_Y, HELP_D);
    swtd::fitToScreen(*this);
    tips.setFinder([this](juce::Component &c, juce::Point<int> pt) -> swtd::Found {
        return panel.find(panel.getLocalPoint(&c, pt));
    });
}

void CollapseEditor::resized()
{
    panel.setBounds(getLocalBounds());
    help.place(HELP_X, HELP_Y, HELP_D);
    if (!sized)
        return;
    const float s = (float)getWidth() / cui::W;
    proc.uiScale = s;
    winsize::remember((double)s);
}

namespace { struct UiKeep {
    juce::SharedResourcePointer<cui::Look> r0;
    juce::SharedResourcePointer<cui::Panel::Skin> r1;
};

} // namespace

juce::AudioProcessorEditor *CollapseProcessor::createEditor() {
    /* the drawn panel (knobs, keys, textures) kept while the plugin is loaded, not only while a window is open:
       closing and opening the editor draws nothing again (freed with this instance, on the message thread) */
    if (!uiKeep) uiKeep = std::make_shared<UiKeep>(); return new CollapseEditor(*this); }
