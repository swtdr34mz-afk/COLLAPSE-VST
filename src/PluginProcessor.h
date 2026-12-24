/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE as a plugin (VST3, AU on the Mac, LV2 on Linux) and a standalone app: the FM-1's physics engine
 * (dsp/core/CollapseCore.h, one per instance) at 44.1 kHz, brought to the host's rate (dsp/Resampler.h); its knobs as
 * the host's parameters; the 16 pattern slots saved with the project.
 * The sequencer (DAWLESS): runs on the host's transport while the host plays, on its own clock (PLAY on the panel)
 * while it is stopped. DAW: no sequencer, the instruments played by MIDI notes only (the web still moves).
 * MIDI notes: the General MIDI drum map (Params.h), the STRING in tune on 60..84; velocity 100 and up accents.
 * Every hit lands on its sample: the engine renders a little ahead (the latency the host is told about). */
#pragma once
#include "HostClock.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include "Params.h"
#include "Resampler.h"
#include "core/CollapseCore.h"
#include "SwtdLink.h"
#include "../common/SwtdLead.h"
#include "../common/SwtdUndo.h"

class CollapseProcessor : public juce::AudioProcessor
{
public:
    std::shared_ptr<void> uiKeep;   /* (the editor's drawn parts, see createEditor) */
private:
public:
    CollapseProcessor();
    ~CollapseProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    static BusesProperties buses();
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "COLLAPSE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    /* the 16 pattern slots as the host's programs */
    int getNumPrograms() override { return NPATTERNS; }
    int getCurrentProgram() override { return slotNow.load(); }
    void setCurrentProgram(int index) override { selectSlot(index); }
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::RangedAudioParameter *param(int p) const { return params[(size_t)p]; }
    float value(int p) const { return params[(size_t)p]->convertFrom0to1(params[(size_t)p]->getValue()); }
    void setValue(int p, float v) { params[(size_t)p]->setValueNotifyingHost(params[(size_t)p]->convertTo0to1(v)); }

    /* the slots: the pattern chosen plays from its next beat (stopped: at once) */
    void selectSlot(int i);
    /* UNDO | REDO: every change of a pattern (message thread); choosing another one is none */
    swtd::History history;
    void beforeSteps(int slot);                  /* its steps and accents */
    void beforeSlot(int slot, const char *what); /* all of it: steps, knobs, name */
    std::atomic<bool> beat{false};               /* D4WN's BEAT leads: it says when, the physics are this machine's (SWTD Link) */
    uint32_t firedNum(int t) const { return core->step_hits[t]; }
    void resetSlot();                            /* the slot back to its factory state */
    bool slotEdited() const;
    pattern_t slotCopy(int i) const;             /* (the values in it are the knobs', for the slot playing) */
    void setStep(int inst, int step, int state); /* 0 off, 1 hit, 2 accent */
    int stepState(int inst, int step) const;
    juce::String slotName(int i) const;
    /* pattern files (Documents/COLLAPSE/Patterns): the slot playing written out / a file read into it */
    static juce::File patternFolder();
    bool savePatternFile(const juce::File &f);
    bool loadPatternFile(const juce::File &f);
    std::array<juce::String, NPATTERNS> names;   /* a slot's name (a file read into it takes the file's) */

    /* the panel: its transport (DAWLESS, the host stopped), its hits, its pads */
    void setInternalPlay(bool on) { internalPlay.store(on); }
    /* PLAY/STOP while the host plays: the pattern drops in on the next bar, STOP takes it out */
    void setHostArm(bool on) { hostArm.store(on); }
    bool hostArmed() const { return hostArm.load(); }
    juce::File writeMidi(int slot) const;        /* the pattern as a MIDI file (GM drum notes), in the temp folder */
    bool internalPlaying() const { return internalPlay.load(); }
    void hit(int inst, float vel);
    std::atomic<uint32_t> padsHeld{0};           /* PERFORM: the pads held (bit P_*) */
    std::atomic<uint32_t> mutes{0};              /* the instruments muted */
    std::atomic<int> picked{0};                  /* the instrument the panel edits */
    std::atomic<int> stepPage{0};
    std::atomic<bool> perform{false};
    std::atomic<float> uiScale{0.0f};            /* 0: not set yet */

    /* what the panel shows */
    std::atomic<uint32_t> hostSteps{0};          /* the DAW's sixteenths played so far (for the clock's test) */
    std::atomic<int> stepNow{-1};
    std::atomic<int> trackStep[NINST];
    std::atomic<float> env[NINST], energy[NINST], disp[NINST][4];
    std::atomic<bool> playing{false}, hostPlaying{false}, nextPending{false}, hostWait{false};
    std::atomic<float> bpmNow{120.0f};

private:
    std::unique_ptr<collapse::Core> core;
    collapse::Resampler rs;
    std::array<juce::RangedAudioParameter *, collapse::NPARAM> params{};
    std::array<float, collapse::NPARAM> vals{};

    /* the slots (steps and, for the slots not playing, their values): written by the panel, read by the audio thread */
    std::array<pattern_t, NPATTERNS> slots{};
    mutable juce::SpinLock slotLock;
    std::atomic<int> slotNow{0}, slotWanted{0};
    int slotBound = 0;                           /* the audio thread's: the slot the engine plays */
    pattern_t live[2]{};                         /* what the engine reads: the one bound, the one waiting for the beat */
    int liveCur = 0;
    bool liveWaiting = false;

    /* the engine runs ahead of the host: its samples rendered (rendered), the read position (pos), in engine samples */
    static constexpr int AHEAD = 128, BLOCK = 128;
    int64_t rendered = 0;
    double pos = 0.0;
    struct Ev {
        int64_t at;
        int kind, inst, step;                    /* kind 0 a hit (inst, vel), 1 the host's sixteenth (step) */
        float vel, semi;
    };
    std::vector<Ev> evq;
    void queue(const Ev &e);
    void renderAhead(int64_t upto, bool dry);
    std::array<std::vector<float>, 18> blk;      /* a block: L, R, then each instrument's pair */

    float sh[5] = {1, 0, 0, 0, 0}, shz[2][2] = {}, shelfDb = -1.0f;   /* WEIGHT's shelf */
    double shelfFs = 0.0;
    float glueEnv = 0.0f;                        /* GLUE's level follower */
    struct Bq {                                  /* a biquad (RBJ), one channel */
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    Bq toneMid[2], toneHi[2], toneLp[2], hfSplit[2];   /* the tone: fat mids, soft highs */
    float hfEnv = 0.0f, dcX[2] = {}, dcY[2] = {};
    double toneFs = 0.0;
    collapse::Os16 osTape[2], osKnee[2];         /* GLUE's tape and the output knee at 16x */
    float busDl[16][256] = {};                   /* the instrument outs wait for those two stages */
    int busW = 0;
    std::atomic<bool> internalPlay{false}, hostArm{true};
    HostClock clock;                             /* (the DAW's, without its rounding) */
    bool wasHostPlaying = false, wasInternal = false, hostGate = true;
    juce::AbstractFifo hitFifo{64};
    int quietFor = 0;                            /* samples of silence so far: after 3 s the engine rests */
    std::array<std::pair<int, float>, 64> hits;
    juce::MidiBuffer midiOut;

    void loadSlotIntoParams(int i);
    void handleMidi(const juce::MidiMessage &m, int64_t at, double beats);
    bool hostMessage(const juce::MidiMessage &m);
    bool hostHit(int inst, int slot, double beats, int64_t at);
    void writeLink(juce::XmlElement &xml) const;
    void playSlot(int slot);                     /* (led: the engine on a slot that is not the one chosen; under the lock) */
    bool led = false;
    int ledSlot = 0;
    double ledSwing = 0.0, ledBpm = 120.0;
    swtd::LeadGrid grid;
    swtd::link::LateMidi waiting;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CollapseProcessor)
};
