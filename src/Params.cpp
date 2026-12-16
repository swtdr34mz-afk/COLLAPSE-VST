/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "Params.h"
#include <cmath>

namespace collapse
{
static const char *const TP_NAME[NTP] = {"K1", "K2", "K3", "K4", "FM", "GRAIN", "FILTER", "CHAOS", "TYPE", "HARD", "POS",
                                         "BOUNCE", "RATE", "DEPTH", "SHAPE", "TARGET", "LEVEL", "LENGTH", "LINK"};
static const char *const GP_NAME[NGP] = {"MASS", "CHAOS", "BPM", "SWING", "DRIFT", "DRIVE", "SPACE", "PITCH", "GLITCH",
                                         "TENSION", "DAMP", "REACH", "ERODE", "MORPH", "ENTANGLE", "RIPPLE", "VOLUME",
                                         "WEIGHT", "WIDTH", "GLUE"};
const char *trackParamName(int k) { return k >= 0 && k < NTP ? TP_NAME[k] : ""; }
const char *globalParamName(int k) { return k >= 0 && k < NGP ? GP_NAME[k] : ""; }

const macro_t *knobOf(int param)
{
    if (param < NINST * NTP) {
        const int t = param / NTP, k = param % NTP;
        if (k <= TP_K4)
            return &INST[t].knob[k];
        if (k <= TP_CHAOS)
            return &ENGINE_KNOB[k - TP_FM];
        if (k <= TP_BOUNCE)
            return &EXCITE_KNOB[k - TP_TYPE];
        if (k <= TP_TARGET)
            return &MOTION_KNOB[k - TP_RATE];
        if (k == TP_LINK)
            return &WEB_KNOB[WB_LINK];
        return nullptr;
    }
    switch (param - NINST * NTP) {
    case G_MASS: return &MASS_KNOB;
    case G_CHAOS: return &CHAOS_KNOB;
    case G_SWING: return &GENERAL_KNOB[1];
    case G_DRIFT: return &GENERAL_KNOB[2];
    case G_DRIVE: return &MASTER_KNOB[0];
    case G_SPACE: return &MASTER_KNOB[1];
    case G_PITCH: return &MASTER_KNOB[2];
    case G_GLITCH: return &MASTER_KNOB[3];
    case G_TENSION: return &WEB_KNOB[WB_TENSION];
    case G_DAMP: return &WEB_KNOB[WB_DAMPING];
    case G_REACH: return &WEB_KNOB[WB_REACH];
    case G_ERODE: case G_MORPH: case G_ENTANGLE: case G_RIPPLE: return &MUTATE_KNOB[param - NINST * NTP - G_ERODE];
    default: return nullptr;
    }
}

juce::String valueText(int param, float v)
{
    const int g = param - NINST * NTP;
    if (g == G_BPM)
        return juce::String(juce::roundToInt(v));
    if (g == G_VOLUME)
        return v <= 0.0f ? juce::String("-inf dB") : juce::String(juce::Decibels::gainToDecibels(v), 1) + " dB";
    if (g == G_WEIGHT)
        return "+" + juce::String(v / 127.0f * 9.0f, 1) + " dB LOWS";
    if (g == G_WIDTH)
        return v < 1.0f ? juce::String("MONO (FM-1)") : juce::String(juce::roundToInt(v / 127.0f * 150.0f)) + " %";
    if (g == G_GLUE)
        return v < 1.0f ? juce::String("OFF") : juce::String(juce::roundToInt(v / 127.0f * 100.0f)) + " %";
    if (param < NINST * NTP && param % NTP == TP_LEVEL) {   /* (in decibels, like the engine: 100 = 0 dB, 0.3 dB a step) */
        const int l = juce::roundToInt(v);
        if (l <= 0)
            return "OFF";
        const float db = (float)(l - 100) * 0.3f;
        return (db >= 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
    }
    if (param < NINST * NTP && param % NTP == TP_LEN)
        return juce::String(juce::roundToInt(v)) + " steps";
    const macro_t *m = knobOf(param);
    if (!m || !m->nzones)
        return juce::String(juce::roundToInt(v));
    int best = 0;
    float d = 1e9f;
    for (int z = 0; z < m->nzones; ++z)
        if (std::fabs(v - (float)m->centre[z]) < d) {
            d = std::fabs(v - (float)m->centre[z]);
            best = z;
        }
    const char *name = m->zone[best];
    if (!name && param < NINST * NTP && param % NTP == TP_TARGET)   /* MOTION's TARGET: the instrument's own knobs */
        name = INST[param / NTP].knob[best].name;
    const juce::String n(name ? name : "");
    return d < 4.0f ? n : n + " " + juce::String(juce::roundToInt(v));
}

static uint8_t u8(float v) { return (uint8_t)juce::jlimit(0, 127, juce::roundToInt(v)); }

void toPattern(const float *x, pattern_t &p)
{
    for (int t = 0; t < NINST; ++t) {
        track_t &tr = p.tr[t];
        const float *v = x + t * NTP;
        for (int k = 0; k < 4; ++k) {
            tr.p[k] = u8(v[TP_K1 + k]);
            tr.fx[k] = u8(v[TP_FM + k]);
            tr.exc[k] = u8(v[TP_TYPE + k]);
            tr.mot[k] = u8(v[TP_RATE + k]);
        }
        tr.level = u8(v[TP_LEVEL]);
        tr.len = (uint8_t)juce::jlimit(1, 64, juce::roundToInt(v[TP_LEN]));
        tr.link = u8(v[TP_LINK]);
    }
    const float *g = x + NINST * NTP;
    p.mass = u8(g[G_MASS]);
    p.chaos = u8(g[G_CHAOS]);
    p.bpm = (uint8_t)juce::jlimit(60, 187, juce::roundToInt(g[G_BPM]));
    p.swing = u8(g[G_SWING]);
    p.drift = u8(g[G_DRIFT]);
    p.drive = u8(g[G_DRIVE]);
    p.space = u8(g[G_SPACE]);
    p.pitch = u8(g[G_PITCH]);
    p.glitch = u8(g[G_GLITCH]);
    p.web[WB_TENSION] = u8(g[G_TENSION]);
    p.web[WB_DAMPING] = u8(g[G_DAMP]);
    p.web[WB_REACH] = u8(g[G_REACH]);
}

void fromPattern(const pattern_t &p, float *x)
{
    for (int t = 0; t < NINST; ++t) {
        const track_t &tr = p.tr[t];
        float *v = x + t * NTP;
        for (int k = 0; k < 4; ++k) {
            v[TP_K1 + k] = tr.p[k];
            v[TP_FM + k] = tr.fx[k];
            v[TP_TYPE + k] = tr.exc[k];
            v[TP_RATE + k] = tr.mot[k];
        }
        v[TP_LEVEL] = tr.level;
        v[TP_LEN] = tr.len;
        v[TP_LINK] = tr.link;
    }
    float *g = x + NINST * NTP;
    g[G_MASS] = p.mass;
    g[G_CHAOS] = p.chaos;
    g[G_BPM] = p.bpm;
    g[G_SWING] = p.swing;
    g[G_DRIFT] = p.drift;
    g[G_DRIVE] = p.drive;
    g[G_SPACE] = p.space;
    g[G_PITCH] = p.pitch;
    g[G_GLITCH] = p.glitch;
    g[G_TENSION] = p.web[WB_TENSION];
    g[G_DAMP] = p.web[WB_DAMPING];
    g[G_REACH] = p.web[WB_REACH];
}
} // namespace collapse
