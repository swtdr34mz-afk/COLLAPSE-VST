/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The host's parameters: every knob on the panel (so each has the host's menu, MIDI learn and automation). Each
 * instrument's 19 (its sound, ENGINE, EXCITE, MOTION, level, length, link), then the pattern's own (the macros, the
 * clock, the master, the web, MUTATE), then the plugin's (volume, the sequencer's mode, the colour). Values 0..127 as
 * on the FM-1 (lengths 1..64). */
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "engine.h"

namespace collapse
{
enum TrackParam { TP_K1, TP_K2, TP_K3, TP_K4, TP_FM, TP_GRAIN, TP_FILTER, TP_CHAOS, TP_TYPE, TP_HARD, TP_POS, TP_BOUNCE,
                  TP_RATE, TP_DEPTH, TP_SHAPE, TP_TARGET, TP_LEVEL, TP_LEN, TP_LINK, NTP };
enum GlobalParam { G_MASS, G_CHAOS, G_BPM, G_SWING, G_DRIFT, G_DRIVE, G_SPACE, G_PITCH, G_GLITCH, G_TENSION, G_DAMP,
                   G_REACH, G_ERODE, G_MORPH, G_ENTANGLE, G_RIPPLE, G_VOLUME, G_SEQMODE, G_COLOR, NGP };
constexpr int NPARAM = NINST * NTP + NGP;
constexpr int tp(int inst, int k) { return inst * NTP + k; }
constexpr int gp(int k) { return NINST * NTP + k; }
constexpr int NCOLORS = 5;
inline const char *const COLOR_NAME[NCOLORS] = {"LIME", "VIOLET", "CYAN", "PINK", "SILVER"};

/* MIDI notes: the General MIDI drum map (KICK 36 .. PLATE 49), and the STRING played in tune on 60..84 (60: its note
 * as set) */
inline const int GM_NOTE[NINST] = {36, 38, 42, 39, 45, 35, 49, 51};
constexpr int STRING_KEYS_LO = 60, STRING_KEYS_HI = 84;

const char *trackParamName(int k);       /* "TUNE" .. as the instrument names its four, else the page's */
const char *globalParamName(int k);
/* a value's name: the nearest sweetspot (as the FM-1's display shows it), else its number */
juce::String valueText(int param, float v);
/* the parameter's knob (its sweetspots), or null */
const macro_t *knobOf(int param);
/* the parameters <-> a pattern */
void toPattern(const float *values, pattern_t &p);
void fromPattern(const pattern_t &p, float *values);
} // namespace collapse
