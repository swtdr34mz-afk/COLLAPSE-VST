#include <numeric>
/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "PluginProcessor.h"
#include "SwtdLink.h"
#include "PluginEditor.h"
#include "SwtdFolder.h"

using namespace collapse;

static const char *const INST_ID[NINST] = {"kick", "snare", "hats", "glitch", "perc", "bass", "plate", "string"};
static const char *const TP_ID[NTP] = {"k1", "k2", "k3", "k4", "fm", "grain", "filter", "chaos", "type", "hard", "pos",
                                       "bounce", "rate", "depth", "shape", "target", "level", "len", "link"};
static const char *const GP_ID[NGP] = {"mass", "chaos", "bpm", "swing", "drift", "drive", "space", "pitch", "glitch",
                                       "tension", "damp", "reach", "erode", "morph", "entangle", "ripple", "volume",
                                       "weight", "width", "glue"};

static juce::String paramId(int p)
{
    return p < NINST * NTP ? juce::String(INST_ID[p / NTP]) + "_" + TP_ID[p % NTP] : juce::String(GP_ID[p - NINST * NTP]);
}
static juce::String paramName(int p)
{
    if (p < NINST * NTP) {
        const int t = p / NTP, k = p % NTP;
        return juce::String(INST[t].name) + " " + (k <= TP_K4 ? INST[t].knob[k].name : trackParamName(k));
    }
    return globalParamName(p - NINST * NTP);
}

juce::AudioProcessorValueTreeState::ParameterLayout CollapseProcessor::createLayout()
{
    pattern_t f;
    factory_load(0, &f);
    plugin_voicing(&f);
    float def[NPARAM] = {};
    fromPattern(f, def);
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int p = 0; p < NPARAM; ++p) {
        const int g = p - NINST * NTP;
        juce::NormalisableRange<float> r(0.0f, 127.0f, 1.0f);
        float d = def[p];
        if (p < NINST * NTP && p % NTP == TP_LEN)
            r = {1.0f, 64.0f, 1.0f};
        else if (g == G_BPM)
            r = {60.0f, 187.0f, 1.0f};
        else if (g == G_VOLUME)
            r = {0.0f, 2.0f, 0.0f, 0.5f}, d = 1.0f;
        else if (g == G_WEIGHT || g == G_WIDTH)
            d = 64.0f;
        else if (g == G_GLUE)
            d = 50.0f;
        else if (g >= G_ERODE && g <= G_RIPPLE)
            d = 0.0f;
        auto attr = juce::AudioParameterFloatAttributes().withStringFromValueFunction(
            [p](float v, int) { return valueText(p, v); });
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{paramId(p), 1}, paramName(p), r, d, attr));
    }
    return l;
}

CollapseProcessor::CollapseProcessor()
    : AudioProcessor(buses()), apvts(*this, nullptr, "COLLAPSE", createLayout())
{
    for (int p = 0; p < NPARAM; ++p)
        params[(size_t)p] = apvts.getParameter(paramId(p));
    for (int i = 0; i < NPATTERNS; ++i) {
        factory_load(i, &slots[(size_t)i]);
        plugin_voicing(&slots[(size_t)i]);
        names[(size_t)i] = FACTORY[i].name;
    }
    for (int t = 0; t < NINST; ++t) {
        trackStep[t] = -1;
        env[t] = energy[t] = 0.0f;
        for (int k = 0; k < 4; ++k)
            disp[t][k] = 0.0f;
    }
    core = std::make_unique<Core>();
    core->eng_init();
    core->eng_hq_space(true);
    core->eng_aa(true);
    core->eng_guard(true);                       /* (nothing rings or whistles on its own; quiet within 3 s of STOP) */                          /* (every saturation at 16x: no aliasing) */                    /* (the plugin's room: dense, dark, wide) */
    live[0] = slots[0];
    core->eng_bind(&live[0]);
    for (auto &b : blk)
        b.assign(BLOCK, 0.0f);
    evq.reserve(1024);
}

juce::AudioProcessor::BusesProperties CollapseProcessor::buses()
{
    auto b = BusesProperties().withOutput("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < NINST; ++i)
        b = b.withOutput(INST[i].name, juce::AudioChannelSet::stereo(), false);
    return b;
}

bool CollapseProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    auto o = layouts.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::stereo() && o != juce::AudioChannelSet::mono())
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b) {
        auto s = layouts.getChannelSet(false, b);
        if (!s.isDisabled() && s != juce::AudioChannelSet::stereo() && s != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

void CollapseProcessor::prepareToPlay(double sampleRate, int)
{
    rs.prepare(sampleRate, 18);
    rendered = 0;
    pos = 0.0;
    evq.clear();
    /* a hit reaches the output AHEAD + the resampler's half later (in engine samples): the host is told */
    setLatencySamples(juce::roundToInt((AHEAD + Resampler::latency() + collapse::Core::aa_latency()) * sampleRate / 44100.0)
                      + 2 * collapse::Os16::latency());   /* (+ GLUE's tape and the knee, at the host's rate) */
}

/* ------------------------------------------------------------------ the slots --- */
const juce::String CollapseProcessor::getProgramName(int index) { return slotName(index); }
juce::String CollapseProcessor::slotName(int i) const
{
    return juce::isPositiveAndBelow(i, NPATTERNS) ? names[(size_t)i] : juce::String();
}

void CollapseProcessor::loadSlotIntoParams(int i)
{
    float v[NPARAM];
    for (int p = 0; p < NPARAM; ++p)
        v[p] = value(p);
    {
        const juce::SpinLock::ScopedLockType l(slotLock);
        fromPattern(slots[(size_t)i], v);
    }
    for (int p = 0; p < NINST * NTP + G_REACH + 1; ++p)   /* (MUTATE, volume and the mode stay) */
        if (std::abs(value(p) - v[p]) > 0.001f)
            setValue(p, v[p]);
}

void CollapseProcessor::selectSlot(int i)
{
    if (!juce::isPositiveAndBelow(i, NPATTERNS) || i == slotNow.load())
        return;
    {                                            /* the slot left keeps its knobs as they are */
        float v[NPARAM];
        for (int p = 0; p < NPARAM; ++p)
            v[p] = value(p);
        const juce::SpinLock::ScopedLockType l(slotLock);
        toPattern(v, slots[(size_t)slotNow.load()]);
    }
    slotNow = i;
    loadSlotIntoParams(i);
    slotWanted = i;
}

void CollapseProcessor::beforeSteps(int i)
{
    history.before("steps " + juce::String(i), "STEPS", [this, i]() -> swtd::History::Restore {
        return [this, i, p = std::make_shared<pattern_t>(slotCopy(i))] {
            const juce::SpinLock::ScopedLockType l(slotLock);
            for (int t = 0; t < NINST; ++t)
                for (int k = 0; k < 2; ++k) {
                    slots[(size_t)i].tr[t].steps[k] = p->tr[t].steps[k];
                    slots[(size_t)i].tr[t].acc[k] = p->tr[t].acc[k];
                }
        };
    });
}

void CollapseProcessor::beforeSlot(int i, const char *what)
{
    history.before(what, what, [this, i]() -> swtd::History::Restore {
        return [this, i, p = std::make_shared<pattern_t>(slotCopy(i)), name = names[(size_t)i]] {
            {
                const juce::SpinLock::ScopedLockType l(slotLock);
                slots[(size_t)i] = *p;
                names[(size_t)i] = name;
            }
            if (i == slotNow.load())
                loadSlotIntoParams(i);
        };
    });
}

void CollapseProcessor::resetSlot()
{
    const int i = slotNow.load();
    beforeSlot(i, "RESET");
    {
        const juce::SpinLock::ScopedLockType l(slotLock);
        factory_load(i, &slots[(size_t)i]);
        plugin_voicing(&slots[(size_t)i]);
        names[(size_t)i] = FACTORY[i].name;
    }
    loadSlotIntoParams(i);
}

bool CollapseProcessor::slotEdited() const
{
    pattern_t f, cur = slotCopy(slotNow.load());
    factory_load(slotNow.load(), &f);
    plugin_voicing(&f);
    return std::memcmp(&f, &cur, sizeof f) != 0;
}

pattern_t CollapseProcessor::slotCopy(int i) const
{
    pattern_t p;
    {
        const juce::SpinLock::ScopedLockType l(slotLock);
        p = slots[(size_t)i];
    }
    if (i == slotNow.load()) {
        float v[NPARAM];
        for (int k = 0; k < NPARAM; ++k)
            v[k] = value(k);
        toPattern(v, p);
    }
    return p;
}

void CollapseProcessor::setStep(int inst, int step, int state)
{
    if (!juce::isPositiveAndBelow(inst, NINST) || !juce::isPositiveAndBelow(step, NSTEPS))
        return;
    beforeSteps(slotNow.load());
    const juce::SpinLock::ScopedLockType l(slotLock);
    track_t &t = slots[(size_t)slotNow.load()].tr[inst];
    const uint32_t b = 1u << (step & 31);
    t.steps[step >> 5] = state ? t.steps[step >> 5] | b : t.steps[step >> 5] & ~b;
    t.acc[step >> 5] = state == 2 ? t.acc[step >> 5] | b : t.acc[step >> 5] & ~b;
}

int CollapseProcessor::stepState(int inst, int step) const
{
    const juce::SpinLock::ScopedLockType l(slotLock);
    const track_t &t = slots[(size_t)slotNow.load()].tr[inst];
    return step_acc(&t, step) ? 2 : step_on(&t, step) ? 1 : 0;
}

/* ------------------------------------------------------------ pattern files --- */
juce::File CollapseProcessor::patternFolder()
{
    return swtd::folder::of("COLLAPSE").getChildFile("Patterns");
}

bool CollapseProcessor::savePatternFile(const juce::File &f)
{
    const pattern_t p = slotCopy(slotNow.load());
    juce::XmlElement x("COLLAPSE_PATTERN");
    x.setAttribute("version", 1);
    x.setAttribute("name", f.getFileNameWithoutExtension());
    juce::MemoryBlock mb(&p, sizeof p);
    x.setAttribute("data", mb.toBase64Encoding());
    f.getParentDirectory().createDirectory();
    return x.writeTo(f);
}

bool CollapseProcessor::loadPatternFile(const juce::File &f)
{
    auto x = juce::XmlDocument::parse(f);
    if (!x || !x->hasTagName("COLLAPSE_PATTERN"))
        return false;
    juce::MemoryBlock mb;
    if (!mb.fromBase64Encoding(x->getStringAttribute("data")) || mb.getSize() != sizeof(pattern_t))
        return false;
    const int i = slotNow.load();
    beforeSlot(i, "LOAD");
    {
        const juce::SpinLock::ScopedLockType l(slotLock);
        std::memcpy(&slots[(size_t)i], mb.getData(), sizeof(pattern_t));
        names[(size_t)i] = x->getStringAttribute("name", f.getFileNameWithoutExtension()).toUpperCase();
    }
    loadSlotIntoParams(i);
    return true;
}

/* ------------------------------------------------------------------ playing --- */
void CollapseProcessor::hit(int inst, float vel)
{
    int s1, n1, s2, n2;
    hitFifo.prepareToWrite(1, s1, n1, s2, n2);
    if (n1 > 0)
        hits[(size_t)s1] = {inst, vel};
    hitFifo.finishedWrite(n1 + n2);
}

void CollapseProcessor::queue(const Ev &e)
{
    evq.push_back(e);
}

/* ------------------------------------------------------------------------- SWTD Link: a host that leads (D4WN's BEAT) */
static int ownLength(const track_t &t) { return t.len >= 1 && t.len <= 64 ? t.len : 16; }
static int leadLength(const pattern_t &p)
{
    int all = 16;
    for (auto &t : p.tr)
        if (all > 0 && (t.steps[0] | t.steps[1]))
            all = swtd::leadRound(all, ownLength(t));
    return all;
}
static int linkVel(const track_t &t, int i)
{
    const int s = i % ownLength(t);
    return !step_on(&t, s) ? 0 : step_acc(&t, s) ? 127 : 100;
}

/* the pattern chosen, and every other one that is not as it came (those are free: a host puts its variations there, RESET
   brings the factory's back) */
void CollapseProcessor::writeLink(juce::XmlElement &xml) const
{
    const int cur = slotNow.load();
    std::vector<swtd::link::Pattern> ps;
    std::vector<int> none;
    auto add = [&](int i, const pattern_t &p) {
        swtd::link::Pattern q;
        q.n = i; q.length = leadLength(p);
        q.name = slotName(i);
        for (int t = 0; t < NINST; ++t) {
            swtd::link::Row w;
            w.note = GM_NOTE[t];
            for (int s = 0; s < q.length; ++s) {
                w.steps.push_back(linkVel(p.tr[t], s));
                w.chance.push_back(100);
            }
            q.rows.push_back(w);
        }
        ps.push_back(q);
    };
    const pattern_t now = slotCopy(cur);
    if (leadLength(now) == 0) { swtd::link::whole(xml, false); return; }     /* (tracks of 13 and 15 steps: not round in four bars, it plays itself) */
    add(cur, now);
    for (int i = 0; i < NPATTERNS; ++i) {
        const pattern_t p = slotCopy(i);
        pattern_t f;
        factory_load(i, &f);
        plugin_voicing(&f);
        bool as = true;
        for (int t = 0; t < NINST; ++t)
            as = as && std::memcmp(p.tr[t].steps, f.tr[t].steps, sizeof f.tr[t].steps) == 0 && std::memcmp(p.tr[t].acc, f.tr[t].acc, sizeof f.tr[t].acc) == 0;
        if (i == cur || as)
            continue;
        if (leadLength(p) > 0)
            add(i, p);
        else
            none.push_back(i);           /* (yours, but no grid can show it: a host must not write over it) */
    }
    swtd::link::whole(xml, true, ps);
    swtd::link::taken(xml, none);
}

/* an instrument's steps in one of the patterns as the host has them now, or a pattern copied with its sound (audio thread, under
   the lock). Where the host's grid shows a step several times (a track of 12), the place that changed counts */
bool CollapseProcessor::hostMessage(const juce::MidiMessage &m)
{
    int pn = 0, note = 0, len = 0;
    juce::uint8 vel[64], prob[64];
    const int kind = swtd::link::readHost(m, pn, note, len, vel, prob, 64);
    if (kind == 0)
        return false;
    if (kind == 3) {
        slots[(size_t)note] = slots[(size_t)pn];
        if (pn == slotNow.load())
            toPattern(vals.data(), slots[(size_t)note]);
        return true;
    }
    auto cls = [](int v) { return v == 0 ? 0 : v >= 114 ? 2 : 1; };
    for (int t = 0; t < NINST; ++t) {
        if (GM_NOTE[t] != note)
            continue;
        track_t &tr = slots[(size_t)pn].tr[t];
        track_t was = tr;
        if (pn == slotNow.load()) {              /* (its length: the knob's) */
            pattern_t k = slots[(size_t)pn];
            toPattern(vals.data(), k);
            was.len = k.tr[t].len;
        }
        for (int i = 0; i < len; ++i) {
            const int c = cls(vel[i]), s = i % ownLength(was);
            if (c == cls(linkVel(was, i)))
                continue;
            const uint32_t b = 1u << (s & 31);
            tr.steps[s >> 5] = c ? tr.steps[s >> 5] | b : tr.steps[s >> 5] & ~b;
            tr.acc[s >> 5] = c == 2 ? tr.acc[s >> 5] | b : tr.acc[s >> 5] & ~b;
        }
    }
    return true;
}

void CollapseProcessor::playSlot(int slot)
{
    pattern_t &now = live[liveCur];
    pattern_t p = slots[(size_t)slot];
    if (slot == slotNow.load())
        toPattern(vals.data(), p);
    now = p;
}

bool CollapseProcessor::hostHit(int inst, int slot, double beats, int64_t at)
{
    if (!juce::isPositiveAndBelow(slot, NPATTERNS))
        return false;
    if (slot != ledSlot) {
        ledSlot = slot;
        playSlot(slot);
    }
    const pattern_t &p = live[liveCur];
    const track_t &t = p.tr[inst];
    const int all = juce::jmax(16, leadLength(p));
    const int s = grid.place(slot, all, beats, [&](int k) { return step_on(&t, k % ownLength(t)) != 0; });
    if (s < 0)
        return false;
    const double late = (swtd::LeadGrid::sixteenth(beats) & 1) ? ledSwing / 4.0 * 60.0 / juce::jmax(20.0, ledBpm) * 44100.0 : 0.0;
    queue({at + (int64_t)late, 2, inst, s, 0.0f, 0.0f});
    return true;
}

void CollapseProcessor::handleMidi(const juce::MidiMessage &m, int64_t at, double beats)
{
    if (m.isSysEx()) {
        hostMessage(m);
        return;
    }
    if (led && m.isNoteOn())
        for (int t = 0; t < NINST; ++t)
            if (GM_NOTE[t] == m.getNoteNumber() && hostHit(t, m.getChannel() - 1, beats, at))
                return;
    if (!m.isNoteOn())
        return;
    const int n = m.getNoteNumber();
    const float vel = m.getVelocity() >= 100 ? 1.0f : 0.68f * (float)m.getVelocity() / 99.0f + 0.12f;
    for (int t = 0; t < NINST; ++t)
        if (GM_NOTE[t] == n)
            queue({at, 0, t, 0, vel, 0.0f});
    if (n >= STRING_KEYS_LO && n <= STRING_KEYS_HI)   /* the STRING in tune: 60 its note as set */
        queue({at, 0, I_STRING, 0, vel, (float)(n - STRING_KEYS_LO)});
}

/* the engine's blocks up to engine sample `upto`, the queued hits and steps each at its sample */
void CollapseProcessor::renderAhead(int64_t upto, bool dry)
{
    while (rendered < upto) {
        const int64_t end = rendered + BLOCK;
        for (size_t k = 0; k < evq.size();) {
            const Ev &e = evq[k];
            if (e.at < end) {
                const uint32_t at = (uint32_t)juce::jlimit<int64_t>(0, BLOCK - 1, e.at - rendered);
                if (e.kind == 0)
                    core->eng_hit_at(e.inst, e.vel, at, e.semi);
                else if (e.kind == 2)
                    core->eng_led_hit(at, e.step, e.inst);
                else
                    core->eng_host_step(at, e.step), hostSteps.fetch_add(1);
                evq.erase(evq.begin() + (long)k);
            } else {
                ++k;
            }
        }
        float *d[16];
        for (int c = 0; c < 16; ++c)
            d[c] = blk[(size_t)(2 + c)].data();
        core->eng_render(blk[0].data(), blk[1].data(), dry ? d : nullptr, BLOCK, 1.0f);
        int done = 0;
        while (done < BLOCK) {                   /* into the ring (it may wrap) */
            const int n = juce::jmin(BLOCK - done, Resampler::room(rendered + done));
            for (int c = 0; c < (dry ? 18 : 2); ++c)
                std::memcpy(rs.writePtr(c, rendered + done), blk[(size_t)c].data() + done, sizeof(float) * (size_t)n);
            done += n;
        }
        rendered = end;
    }
}

void CollapseProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int N = buffer.getNumSamples();
    const double r = rs.step();
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

    /* the knobs into the pattern the engine reads (the one waiting for the beat, while one waits) */
    for (int p = 0; p < NPARAM; ++p)
        vals[(size_t)p] = value(p);
    const int want = slotWanted.load();
    {
        bool hostRuns = false;
        if (auto *ph = getPlayHead())
            if (auto info = ph->getPosition())
                hostRuns = info->getIsPlaying();
        const bool now = beat.load() && hostRuns;
        if (now && !led) {
            grid = {};
            ledSlot = want;
        }
        led = now;
        core->led = now ? 1 : 0;
    }
    if (led && !liveWaiting)
        slotBound = ledSlot;                     /* (the host says which pattern plays) */
    if (!led && want != slotBound && !liveWaiting) {
        const juce::SpinLock::ScopedTryLockType l(slotLock);
        if (l.isLocked()) {
            live[1 - liveCur] = slots[(size_t)want];
            core->eng_bind_next(&live[1 - liveCur]);
            liveWaiting = true;
            slotBound = want;
        }
    }
    if (liveWaiting && !core->eng_next_pending()) {
        liveCur = 1 - liveCur;
        liveWaiting = false;
    }
    pattern_t &target = live[liveWaiting ? 1 - liveCur : liveCur];
    if (!led || slotBound == slotNow.load())
        toPattern(vals.data(), target);
    {
        const juce::SpinLock::ScopedTryLockType l(slotLock);
        if (l.isLocked() && led && slotBound != slotNow.load())
            target = slots[(size_t)slotBound];   /* (with the knobs it was left with) */
        else if (l.isLocked())
            for (int t = 0; t < NINST; ++t) {
                const track_t &s = slots[(size_t)slotBound].tr[t];
                target.tr[t].steps[0] = s.steps[0];
                target.tr[t].steps[1] = s.steps[1];
                target.tr[t].acc[0] = s.acc[0];
                target.tr[t].acc[1] = s.acc[1];
            }
    }
    for (int k = 0; k < 4; ++k)
        core->eng_mutate(k, juce::roundToInt(vals[(size_t)gp(G_ERODE + k)]));
    core->eng_pads(perform.load() ? padsHeld.load() : 0u);
    core->eng_width(vals[(size_t)gp(G_WIDTH)] / 127.0f * 1.5f);
    {
        const uint32_t mu = mutes.load();
        for (int t = 0; t < NINST; ++t)
            core->eng_mute(t, (int)((mu >> t) & 1u));
    }

    /* the transport: the host's while it plays, else the panel's PLAY (the sequencer always plays: no MIDI-only mode) */
    bool hp = false;
    double ppq = 0.0, bpm = 120.0;
    bool tells = false;
    if (auto *ph = getPlayHead())
        if (auto info = ph->getPosition()) {
            hp = info->getIsPlaying();
            if (auto b = info->getBpm())
                bpm = *b;
            if (auto q = info->getPpqPosition())
                ppq = *q, tells = true;
        }
    hostPlaying = hp;
    const double p0 = pos;
    if (hp) {
        core->eng_host(1, (float)bpm);
        /* the sixteenths in this block (odd ones late by the swing, as the engine's own clock has it) */
        clock.block(tells, ppq, bpm / 60.0 / fs * N, N / (0.05 * fs));
        ppq = clock.from;
        const double q1 = clock.to, dq = juce::jmax(1.0e-12, (q1 - ppq) / juce::jmax(1, N));
        const double sw = vals[(size_t)gp(G_SWING)] * (0.33 / 127.0);
        const bool arm = hostArm.load() || led;  /* (led: the host's parts say when it plays) */
        ledSwing = sw;
        ledBpm = bpm;
        if (!wasHostPlaying || !arm)
            hostGate = arm;                      /* (the host starting: in at once; STOP: out at once) */
        for (int64_t k = (int64_t)std::floor(ppq * 4.0) - 1; k <= (int64_t)std::floor(q1 * 4.0) + 1; ++k) {
            const double b = ((double)k + ((k & 1) ? sw : 0.0)) / 4.0;
            if (b + 1e-9 >= ppq && b + 1e-9 < q1 && k >= 0) {
                if (arm && !hostGate && (k & 15) == 0)   /* PLAY pressed: in on the bar */
                    hostGate = true;
                if (!hostGate)
                    continue;
                const double h = juce::jlimit(0.0, (double)N, (b - ppq) / dq);
                queue({(int64_t)std::floor(p0 + h * r) + AHEAD, 1, 0, (int)k, 0.0f, 0.0f});
            }
        }
        bpmNow = (float)bpm;
        hostWait = !hostGate;
    } else {
        hostWait = false;
        clock.stop();
        core->eng_host(0, 0.0f);
        const bool ip = internalPlay.load();
        if (ip != wasInternal)
            core->eng_play(ip ? 1 : 0);
        wasInternal = ip;
        bpmNow = vals[(size_t)gp(G_BPM)];
    }
    wasHostPlaying = hp;

    /* nothing plays and everything has rung out: silence, and the engine (16x oversampled) rests until something comes */
    if (hp || internalPlay.load() || !midi.isEmpty() || hitFifo.getNumReady() > 0 || padsHeld.load() != 0 || !evq.empty())
        quietFor = 0;
    if (quietFor > (int)(3.0 * fs)) {
        buffer.clear();
        midi.clear();
        return;
    }

    /* MIDI in, the panel's hits */
    {
        const double perSample = bpm / 60.0 / fs;
        const juce::SpinLock::ScopedTryLockType l(slotLock);
        if (!l.isLocked())
            waiting.keep(midi, N, ppq);          /* (the panel is writing a pattern this instant: with the next block) */
        else {
            waiting.give(perSample, [&](const juce::MidiMessage &m, double beats) { handleMidi(m, (int64_t)std::floor(p0) + AHEAD, beats); });
            for (const auto md : midi)
                handleMidi(md.getMessage(), (int64_t)std::floor(p0 + md.samplePosition * r) + AHEAD, ppq + md.samplePosition * perSample);
        }
    }
    midiOut.clear();
    {
        int s1, n1, s2, n2;
        hitFifo.prepareToRead(hitFifo.getNumReady(), s1, n1, s2, n2);
        auto one = [&](int i) {
            const auto [inst, vel] = hits[(size_t)i];
            queue({(int64_t)std::floor(p0) + AHEAD, 0, inst, 0, vel, 0.0f});
            const int note = GM_NOTE[inst];      /* (out to the DAW: recordable) */
            midiOut.addEvent(juce::MidiMessage::noteOn(10, note, (juce::uint8)juce::jlimit(1, 127, (int)(vel * 127.0f))), 0);
            midiOut.addEvent(juce::MidiMessage::noteOff(10, note), juce::jmin(N - 1, 64));
        };
        for (int i = 0; i < n1; ++i)
            one(s1 + i);
        for (int i = 0; i < n2; ++i)
            one(s2 + i);
        hitFifo.finishedRead(n1 + n2);
    }
    midi.swapWith(midiOut);

    /* render ahead, then read at the host's rate */
    bool dry = false;
    for (int b = 1; b < getBusCount(false); ++b)
        dry = dry || (getBus(false, b) != nullptr && getBus(false, b)->isEnabled() && getBus(false, b)->getNumberOfChannels() > 0);
    renderAhead(Resampler::needed(p0 + r * N) + 1, dry);
    const float vol = vals[(size_t)gp(G_VOLUME)];
    {   /* WEIGHT: a low shelf (RBJ, S = 1) at 70 Hz */
        const float gdb = vals[(size_t)gp(G_WEIGHT)] / 127.0f * 9.0f;
        if (std::abs(gdb - shelfDb) > 0.01f || shelfFs != fs) {
            shelfDb = gdb;
            shelfFs = fs;
            const double A = std::pow(10.0, gdb / 40.0), w = 2.0 * juce::MathConstants<double>::pi * 70.0 / fs;
            const double cs = std::cos(w), al = std::sin(w) / 2.0 * std::sqrt(2.0), sa = 2.0 * std::sqrt(A) * al;
            const double a0 = (A + 1) + (A - 1) * cs + sa;
            sh[0] = (float)(A * ((A + 1) - (A - 1) * cs + sa) / a0);
            sh[1] = (float)(2 * A * ((A - 1) - (A + 1) * cs) / a0);
            sh[2] = (float)(A * ((A + 1) - (A - 1) * cs - sa) / a0);
            sh[3] = (float)(-2 * ((A - 1) + (A + 1) * cs) / a0);
            sh[4] = (float)(((A + 1) + (A - 1) * cs - sa) / a0);
        }
    }
    const float glue = vals[(size_t)gp(G_GLUE)] / 127.0f;
    const float gThr = juce::Decibels::decibelsToGain(-6.0f - 14.0f * glue), gRatio = 1.0f + 3.0f * glue;
    const float gAtt = 1.0f - std::exp(-1.0f / (0.012f * (float)fs)), gRel = 1.0f - std::exp(-1.0f / (0.16f * (float)fs));
    const float gMake = juce::Decibels::decibelsToGain(5.0f * glue), tape = 1.0f + 1.6f * glue;
    const float tOff = std::tanh(0.04f * glue);
    auto tapeCurve = [glue, tape, tOff](float x) { return x + glue * ((collapse::osTanh(x * tape + 0.04f * glue) - tOff) / tape - x); };
    auto glueIt = [&](float &l, float &r) {
        if (glue <= 0.0f) {                      /* (still through the 16x stage: the same delay on or off) */
            l = osTape[0].run(l, [](float x) { return x; });
            r = osTape[1].run(r, [](float x) { return x; });
            return;
        }
        const float pk = juce::jmax(std::abs(l), std::abs(r));
        glueEnv += (pk - glueEnv) * (pk > glueEnv ? gAtt : gRel);
        float gr = 1.0f;
        if (glueEnv > gThr)
            gr = std::pow(glueEnv / gThr, 1.0f / gRatio - 1.0f);
        l *= gr * gMake, r *= gr * gMake;
        /* tape: a soft, slightly uneven curve (the even harmonics of an old machine) */
        l = osTape[0].run(l, tapeCurve), r = osTape[1].run(r, tapeCurve);   /* (at 16x) */
    };
    auto weight = [this](int ch, float x) {
        float *z = shz[ch];
        const float y = sh[0] * x + z[0];
        z[0] = sh[1] * x - sh[3] * y + z[1];
        z[1] = sh[2] * x - sh[4] * y;
        return y;
    };
    if (toneFs != fs) {                          /* the tone: thick mids, soft highs (kind to ears) */
        toneFs = fs;
        auto design = [fs](Bq &q, int type, double f, double Q, double db) {
            const double A = std::pow(10.0, db / 40.0), w = 2.0 * juce::MathConstants<double>::pi * f / fs;
            const double cs = std::cos(w), al = std::sin(w) / (2.0 * Q);
            double b0, b1, b2, a0, a1, a2;
            if (type == 0) {                     /* bell */
                b0 = 1 + al * A, b1 = -2 * cs, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * cs, a2 = 1 - al / A;
            } else if (type == 1) {              /* high shelf */
                const double sa = 2 * std::sqrt(A) * al;
                b0 = A * ((A + 1) + (A - 1) * cs + sa), b1 = -2 * A * ((A - 1) + (A + 1) * cs), b2 = A * ((A + 1) + (A - 1) * cs - sa);
                a0 = (A + 1) - (A - 1) * cs + sa, a1 = 2 * ((A - 1) - (A + 1) * cs), a2 = (A + 1) - (A - 1) * cs - sa;
            } else if (type == 2) {              /* low-pass */
                b0 = (1 - cs) / 2, b1 = 1 - cs, b2 = (1 - cs) / 2, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
            } else {                             /* high-pass */
                b0 = (1 + cs) / 2, b1 = -(1 + cs), b2 = (1 + cs) / 2, a0 = 1 + al, a1 = -2 * cs, a2 = 1 - al;
            }
            q.b0 = (float)(b0 / a0), q.b1 = (float)(b1 / a0), q.b2 = (float)(b2 / a0), q.a1 = (float)(a1 / a0), q.a2 = (float)(a2 / a0);
        };
        for (int c = 0; c < 2; ++c) {
            design(toneMid[c], 0, 420.0, 0.6, 3.0);
            design(toneHi[c], 1, 4500.0, 0.6, -5.0);
            design(toneLp[c], 2, juce::jmin(11500.0, fs * 0.45), 0.6, 0.0);
            design(hfSplit[c], 3, 5000.0, 0.7, 0.0);
        }
    }
    /* the ears' guard: highs over 5 kHz pulled down when they get loud (up to 12 dB), no DC, never over -3 dBFS */
    const float hfAtt = 1.0f - std::exp(-1.0f / (0.004f * (float)fs)), hfRel = 1.0f - std::exp(-1.0f / (0.25f * (float)fs));
    const float hfThr = 0.03f, dcK = 1.0f - (float)(2.0 * juce::MathConstants<double>::pi * 12.0 / fs);
    auto ears = [&](float &l, float &r) {
        l = toneLp[0].run(toneHi[0].run(toneMid[0].run(l)));
        r = toneLp[1].run(toneHi[1].run(toneMid[1].run(r)));
        const float hl = hfSplit[0].run(l), hr = hfSplit[1].run(r);
        const float pk = juce::jmax(std::abs(hl), std::abs(hr));
        hfEnv += (pk - hfEnv) * (pk > hfEnv ? hfAtt : hfRel);
        if (hfEnv > hfThr) {
            const float cut = juce::jmax(0.25f, std::pow(hfThr / hfEnv, 0.6f)) - 1.0f;   /* (the highs alone, down) */
            l += hl * cut, r += hr * cut;
        }
        dcY[0] = l - dcX[0] + dcK * dcY[0], dcX[0] = l, l = dcY[0];
        dcY[1] = r - dcX[1] + dcK * dcY[1], dcX[1] = r, r = dcY[1];
    };
    auto limit = [this](int ch, float x) {       /* (soft from -6 dBFS, never over -3 dBFS; at 16x) */
        if (!std::isfinite(x))
            return 0.0f;
        return osKnee[ch].run(x, [](float v) {
            return std::abs(v) < 0.5f ? v : (v > 0 ? 1.0f : -1.0f) * (0.5f + 0.205f * collapse::osTanh((std::abs(v) - 0.5f) / 0.205f));
        });
    };
    auto main = getBusBuffer(buffer, false, 0);
    for (int i = 0; i < N; ++i) {
        const double q = p0 + r * i;
        float l = rs.read(0, q), rr = rs.read(1, q);
        glueIt(l, rr);
        l = weight(0, l), rr = weight(1, rr);
        ears(l, rr);
        if (!std::isfinite(l) || !std::isfinite(rr)) {   /* a broken number: silence, and the tone starts clean */
            l = rr = 0.0f;
            for (auto *f : {toneMid, toneHi, toneLp, hfSplit})
                for (int c = 0; c < 2; ++c)
                    f[c].z1 = f[c].z2 = 0.0f;
            for (auto &z : shz)
                z[0] = z[1] = 0.0f;
            hfEnv = dcX[0] = dcX[1] = dcY[0] = dcY[1] = glueEnv = 0.0f;
        }
        const float L = limit(0, l * vol), R = limit(1, rr * vol);
        if (main.getNumChannels() >= 2) {
            main.setSample(0, i, L);
            main.setSample(1, i, R);
        } else if (main.getNumChannels() == 1) {
            main.setSample(0, i, 0.5f * (L + R));
        }
    }
    for (int b = 1; b < getBusCount(false); ++b) {
        auto out = getBusBuffer(buffer, false, b);
        if (out.getNumChannels() == 0)
            continue;
        if (!dry) {
            out.clear();
            continue;
        }
        const int t = b - 1, D = 2 * collapse::Os16::latency();
        for (int i = 0; i < N; ++i) {
            const double q = p0 + r * i;
            const int w = (busW + i) & 255;      /* (delayed like the main out's two 16x stages) */
            float *dl = busDl[2 * t], *dr = busDl[2 * t + 1];
            dl[w] = rs.read(2 + 2 * t, q) * vol, dr[w] = rs.read(3 + 2 * t, q) * vol;
            const float L = dl[(w - D) & 255], R = dr[(w - D) & 255];
            if (out.getNumChannels() >= 2) {
                out.setSample(0, i, L);
                out.setSample(1, i, R);
            } else {
                out.setSample(0, i, 0.5f * (L + R));
            }
        }
    }
    busW = (busW + N) & 255;
    pos = p0 + r * N;
    {
        float pk = 0.0f;
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            pk = juce::jmax(pk, buffer.getMagnitude(c, 0, N));
        quietFor = pk < 1.0e-5f ? juce::jmin(quietFor + N, 1 << 29) : 0;   /* (-100 dBFS) */
    }
    if (pos > 1e12) {                            /* (never, in practice: days) */
        pos -= (double)rendered;
        for (auto &e : evq)
            e.at -= rendered;
        rendered = 0;
    }

    /* what the panel shows */
    stepNow = core->eng_step();
    playing = core->eng_playing() != 0;
    nextPending = liveWaiting;
    for (int t = 0; t < NINST; ++t) {
        trackStep[t] = core->eng_track_step(t);
        env[t] = core->eng_env(t);
        energy[t] = core->eng_energy(t);
        float d4[4];
        core->eng_disp(t, d4);
        for (int k = 0; k < 4; ++k)
            disp[t][k] = d4[k];
    }
}

/* -------------------------------------------------------------------- state --- */
void CollapseProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    {                                            /* the slot playing keeps the knobs */
        float v[NPARAM];
        for (int p = 0; p < NPARAM; ++p)
            v[p] = value(p);
        const juce::SpinLock::ScopedLockType l(slotLock);
        toPattern(v, slots[(size_t)slotNow.load()]);
    }
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    juce::MemoryBlock mb;
    {
        const juce::SpinLock::ScopedLockType l(slotLock);
        mb.append(slots.data(), sizeof(pattern_t) * slots.size());
    }
    xml->setAttribute("slots", mb.toBase64Encoding());
    xml->setAttribute("slot", slotNow.load());
    xml->setAttribute("mode", beat.load() ? "BEAT" : "DAWLESS");
    for (int i = 0; i < NPATTERNS; ++i)
        xml->setAttribute("name" + juce::String(i), names[(size_t)i]);
    xml->setAttribute("uiScale", (double)uiScale.load());
    xml->setAttribute("picked", picked.load());
    {                                            /* SWTD Link: D4WN reads the voices and their knobs from here */
        static const char *const words[] = {"kick","snare","hats","glitch","perc","bass","plate","string"};
        std::vector<swtd::link::Voice> vs;
        for (int i = 0; i < NINST; ++i) {
            swtd::link::Voice v;
            v.name = INST[i].name;
            v.note = GM_NOTE[i];
            v.params = swtd::link::knobs(*this, juce::StringArray::fromTokens(words[i], " ", ""));
            vs.push_back(v);
        }
        swtd::link::write(*xml, vs, "mode", "BEAT");
        writeLink(*xml);
    }
    copyXmlToBinary(*xml, destData);
}

void CollapseProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName(apvts.state.getType()))
        return;
    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding(xml->getStringAttribute("slots")) && mb.getSize() == sizeof(pattern_t) * NPATTERNS) {
        const juce::SpinLock::ScopedLockType l(slotLock);
        std::memcpy(slots.data(), mb.getData(), mb.getSize());
    }
    for (int i = 0; i < NPATTERNS; ++i)
        names[(size_t)i] = xml->getStringAttribute("name" + juce::String(i), FACTORY[i].name);
    const int s = juce::jlimit(0, NPATTERNS - 1, xml->getIntAttribute("slot", 0));
    slotNow = s;
    slotWanted = s;
    uiScale = (float)xml->getDoubleAttribute("uiScale", 0.0);
    picked = juce::jlimit(0, NINST - 1, xml->getIntAttribute("picked", 0));
    beat = xml->getStringAttribute("mode") == "BEAT";
    if (juce::MessageManager::existsAndIsCurrentThread())
        history.clear();
    for (auto *a : {"slots", "slot", "uiScale", "picked", "mode"})
        xml->removeAttribute(a);
    for (int i = 0; i < NPATTERNS; ++i)
        xml->removeAttribute("name" + juce::String(i));
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new CollapseProcessor(); }

juce::File CollapseProcessor::writeMidi(int slot) const
{
    const pattern_t p = slotCopy(slot);
    constexpr int TPQ = 960, T16 = TPQ / 4;
    int total = 16;                              /* (the tracks' own lengths: as long as it takes them to meet, at most 16 bars) */
    for (int t = 0; t < NINST; ++t)
        if (p.tr[t].level > 0 && (p.tr[t].steps[0] | p.tr[t].steps[1])) {
            const int l = juce::jlimit(1, 64, (int)p.tr[t].len);
            total = total / std::gcd(total, l) * l;
            if (total > 256) { total = 256; break; }
        }
    const double sw = p.swing * (0.33 / 127.0);
    juce::MidiMessageSequence seq;
    seq.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / juce::jmax(20.0, (double)p.bpm))), 0);
    seq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0);
    for (int t = 0; t < NINST; ++t) {
        const track_t &tr = p.tr[t];
        if (tr.level == 0)
            continue;
        const int l = juce::jlimit(1, 64, (int)tr.len);
        for (int k = 0; k < total; ++k) {
            const int s = k % l;
            if (!((tr.steps[s >> 5] >> (s & 31)) & 1u))
                continue;
            const bool ac = (tr.acc[s >> 5] >> (s & 31)) & 1u;
            const double at = ((double)k + ((k & 1) ? sw : 0.0)) * T16;
            seq.addEvent(juce::MidiMessage::noteOn(10, GM_NOTE[t], (juce::uint8)(ac ? 127 : 96)), at);
            seq.addEvent(juce::MidiMessage::noteOff(10, GM_NOTE[t]), at + T16 / 2);
        }
    }
    seq.addEvent(juce::MidiMessage::endOfTrack(), (double)total * T16);
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote(TPQ);
    mf.addTrack(seq);
    auto name = juce::File::createLegalFileName("COLLAPSE " + juce::String(slot + 1).paddedLeft('0', 2) + " " + slotName(slot));
    auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("COLLAPSE-MIDI").getChildFile(name + ".mid");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    if (auto os = f.createOutputStream())
        mf.writeTo(*os, 1);
    return f;
}
