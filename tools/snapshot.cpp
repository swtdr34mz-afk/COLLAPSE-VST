#include <cstdlib>
/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* A picture of the editor (a PNG), without a window, for checking the panel - and the plugin's basics on the way: it
 * plays two bars, its state is saved and loaded again.
 *   CollapseShot out.png [scale] [section: -1 none, 0 lens, 1 pod, 2 sequencer] */
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "clocktest.h"
#include "../common/tools/link_test.h"

/* the sequencer on a DAW's clock and on its own: every step once, a pattern change on its beat */
static int clockTest()
{
    return clocktest::run([](int blk, bool chain) {
        auto *p = new CollapseProcessor();
        juce::ignoreUnused(chain);
        p->setPlayConfigDetails(0, p->getTotalNumOutputChannels(), 48000.0, blk);
        p->prepareToPlay(48000.0, blk);

        clocktest::Rig r;
        r.p.reset(p);
        r.fired = [p](int i) { return i ? 0u : p->hostPlaying.load() ? p->hostSteps.load() : (uint32_t)(p->stepNow.load() + 1); };
        r.play = [p] { p->setInternalPlay(true); };
        r.tempo = [p] { return (double)p->bpmNow.load(); };
        return r;
    }, false, false, 7.6, false)   /* (it renders ahead: the count, not the block) */;
}

/* SWTD Link: led by a host = alone; UNDO | REDO */
static int linkTest()
{
    auto make = [](int blk) -> std::unique_ptr<juce::AudioProcessor> {
        auto p = std::make_unique<CollapseProcessor>();
        p->setPlayConfigDetails(0, p->getTotalNumOutputChannels(), 48000.0, blk);
        p->prepareToPlay(48000.0, blk);
        for (int t = 0; t < NINST; ++t)
            for (int s = 0; s < 64; ++s)
                p->setStep(t, s, t == 0 && s % 4 == 0 ? 2 : t == 1 && s % 8 == 4 ? 1 : t == 2 && s % 2 == 1 ? 1 : t == 4 && s % 16 == 10 ? 1 : 0);
        p->setValue(collapse::gp(collapse::G_SWING), 60.0f);
        for (int t = 0; t < NINST; ++t)
            p->setValue(t * collapse::NTP + collapse::TP_LEN, t == 4 ? 12.0f : 16.0f);
        return p;
    };
    linktest::Machine m{make, [](juce::AudioProcessor &p, int i) { return static_cast<CollapseProcessor &>(p).firedNum(i); }, NINST, "BEAT"};
    m.own = 16;
    m.tolerance = 0.2;                           /* (the physics have their chance) */
    int fails = linktest::run(m);
    auto say = [&](const char *what, bool ok) { std::printf("undo, %s: %s\n", what, ok ? "passed" : "FAILED"); fails += ok ? 0 : 1; };
    CollapseProcessor p;
    p.history.clear();
    const int a = p.stepState(3, 5), b = p.stepState(3, 6);
    p.setStep(3, 5, a ? 0 : 1); p.history.close();
    p.setStep(3, 6, b ? 0 : 2); p.history.close();
    p.history.undo();
    bool ok = p.stepState(3, 5) != a && p.stepState(3, 6) == b;
    p.history.undo(); ok = ok && p.stepState(3, 5) == a && !p.history.canUndo();
    p.history.redo(); p.history.redo(); ok = ok && p.stepState(3, 5) != a && p.stepState(3, 6) != b;
    say("steps", ok);
    const int k = collapse::gp(collapse::G_SWING);
    p.setValue(k, 99.0f); p.history.close(); p.resetSlot();
    ok = std::abs(p.value(k) - 99.0f) > 1.0f && p.stepState(3, 5) == a;
    p.history.undo();
    say("RESET", ok && std::abs(p.value(k) - 99.0f) < 0.6f && p.stepState(3, 5) != a);
    return fails;
}

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (std::getenv("SEQTEST") != nullptr)
        return clockTest() + linkTest();
    const juce::String out = argc > 1 ? argv[1] : "shot.png";
    const float scale = argc > 2 ? (float)std::atof(argv[2]) : 1.0f;
    const int section = argc > 3 ? std::atoi(argv[3]) : -1;
    CollapseProcessor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    proc.setInternalPlay(true);
    juce::AudioBuffer<float> buf(2, 512);
    float peak = 0.0f;
    for (int b = 0; b < 200; b++) {
        juce::MidiBuffer m;
        if (b == 20)
            m.addEvent(juce::MidiMessage::noteOn(10, 49, (juce::uint8)120), 7);
        buf.clear();
        proc.processBlock(buf, m);
        peak = juce::jmax(peak, buf.getMagnitude(0, 512));
    }
    juce::MemoryBlock st;
    proc.getStateInformation(st);
    proc.setStateInformation(st.getData(), (int)st.getSize());
    std::printf("processed: peak %.3f, state %d bytes\n", peak, (int)st.getSize());
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    ed->setSize((int)(1440 * scale), (int)(900 * scale));
    auto &panel = dynamic_cast<CollapseEditor *>(ed.get())->getPanel();
    for (int i = 0, n = std::getenv("SHOT_FRAMES") ? std::atoi(std::getenv("SHOT_FRAMES")) : 1; i < n; ++i)
        panel.poll();   /* (SHOT_FRAMES: a later moment of the moving parts) */
    if (section >= 0)
        panel.zoomTo(section);
    if (argc > 4 && juce::String(argv[4]) == "studio")
        panel.setStudio(true);
    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
