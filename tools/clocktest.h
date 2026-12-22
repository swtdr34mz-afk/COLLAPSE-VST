/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz */
/* THE CLOCK's test: a DAW's position as DAWs really tell it (exact, rounded to ticks, a float, jittering, not at all),
 * the own PLAY, and a loop going round inside a block. Every step plays once, and pattern B follows A on its beat.
 * A rig is a fresh plugin: pattern A has all 16 steps on drum 0; with `chain` A has four beats on drum 0, B on drum 1. */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

namespace clocktest
{
struct Head : juce::AudioPlayHead {
    double ppq = 0.0, bpm = 125.0;
    bool tells = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying(true), i.setBpm(bpm);
        if (tells) i.setPpqPosition(ppq);
        return i;
    }
};
struct Rig {
    std::unique_ptr<juce::AudioProcessor> p;
    std::function<uint32_t(int)> fired;     /* the sequencer's hits on drum i so far */
    std::function<void()> play;             /* the own PLAY */
    std::function<double()> tempo;          /* the own tempo */
};
inline int run(const std::function<Rig(int blk, bool chain)> &make, bool chains, bool songInLoop, double beats = 31.6, bool places = true)
{
    const bool talk = std::getenv("SEQTEST") != nullptr;
    int bad = 0, runs = 0;
    static const char *const HOST[6] = { "DAW exact", "DAW ticks", "DAW float", "DAW jitter", "DAW silent", "own PLAY" };
    for (int host = 0; host < 6; ++host)
        for (int blk : { 64, 441, 512, 1024 })
            for (double bpm : { 120.0, 125.0, 133.7 })
                for (int chain = 0; chain < (chains ? 2 : 1); ++chain) {
                    Rig r = make(blk, chain != 0);
                    Head h;
                    h.bpm = bpm, h.tells = host != 4;
                    if (host < 5) r.p->setPlayHead(&h);
                    else r.play();
                    juce::AudioBuffer<float> buf(juce::jmax(2, r.p->getTotalNumOutputChannels()), blk);
                    juce::MidiBuffer m;
                    juce::Random rnd(3);
                    uint32_t n[2] = { 0, 0 };
                    int hits = 0, wrong = 0;
                    double pos = 0.0;
                    const double grid = chain ? 1.0 : 0.25;
                    while (pos < beats) {
                        h.ppq = host == 1 ? std::round(pos * 960.0) / 960.0 : host == 2 ? (double)(float)pos : host == 3 ? juce::jmax(0.0, pos + (rnd.nextDouble() - 0.5) * 0.002) : pos;
                        r.p->processBlock(buf, m);
                        m.clear();
                        const double len = (host < 5 ? bpm : r.tempo()) / 60.0 * blk / 48000.0;
                        const int d0 = (int)(r.fired(0) - n[0]), d1 = (int)(r.fired(1) - n[1]);
                        n[0] += (uint32_t)d0, n[1] += (uint32_t)d1;
                        if (d0 + d1 > 0) {
                            hits += d0 + d1;
                            const double g = std::ceil((pos - 0.004) / grid) * grid;
                            if (g > pos + len + 0.004) ++wrong;
                            if (chain && ((int)std::floor(g / 4.0 + 1.0e-6) % 2 == 0 ? d1 : d0) > 0) ++wrong;
                        }
                        pos += len;
                    }
                    const int want = (int)std::ceil(pos / grid - 1.0e-9);
                    ++runs;
                    if (hits != want || (places && wrong > 0)) {
                        ++bad;
                        if (talk) std::printf("  %-10s block %4d bpm %.1f %s: %d hits for %d, %d in the wrong place\n", HOST[host], blk, bpm, chain ? "chain  " : "pattern", hits, want, wrong);
                    }
                    r.p->setPlayHead(nullptr);
                }
    /* a bar looping in the DAW, going round inside a block: sixteen steps a lap; a song goes on lap by lap */
    for (int blk : { 64, 441, 512, 1024 })
        for (double bpm : { 120.0, 125.0, 133.7 })
            for (int song = 0; song < (songInLoop ? 2 : 1); ++song) {
                Rig r = make(blk, song != 0);
                Head h;
                h.bpm = bpm;
                r.p->setPlayHead(&h);
                juce::AudioBuffer<float> buf(juce::jmax(2, r.p->getTotalNumOutputChannels()), blk);
                juce::MidiBuffer m;
                double pos = 0.0, all = 0.0;
                while (all < 2.0 * beats + 0.5) {
                    h.ppq = pos;
                    r.p->processBlock(buf, m);
                    m.clear();
                    const double len = bpm / 60.0 * blk / 48000.0;
                    pos += len, all += len;
                    if (pos >= 4.0 - 1.0e-9) pos = juce::jmax(0.0, pos - 4.0);
                }
                const int a = (int)r.fired(0), b = (int)r.fired(1);
                const int want = (int)std::ceil(all / (song ? 1.0 : 0.25) - 1.0e-9);
                ++runs;
                if (a + b != want || (song && std::abs(a - b) > 4)) {
                    ++bad;
                    if (talk) std::printf("  DAW loop   block %4d bpm %.1f %s: %d + %d hits for %d\n", blk, bpm, song ? "song   " : "pattern", a, b, want);
                }
                r.p->setPlayHead(nullptr);
            }
    std::printf("the clock: %s (%d of %d runs wrong)\n", bad == 0 ? "passed" : "FAILED", bad, runs);
    return bad == 0 ? 0 : 1;
}
} // namespace clocktest
