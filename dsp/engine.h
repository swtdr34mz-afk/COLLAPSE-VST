/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's sound engine: eight instruments (KICK, SNARE, HATS, GLITCH, PERC, BASS, PLATE, STRING) tied together by springs, the
 * PHYSICS WEB. Every hit is a push: the instrument struck jumps to new parameters, and its neighbours in the web are
 * shoved too; springs pull everything back to the sound that was set, so no two hits sound the same and the groove
 * never falls apart. Two macros rule the web: MASS (light and nervous .. heavy and slow) and CHAOS (which instruments
 * are tied to which, and how hard they push). A sequencer of 16 to 64 steps, an internal clock or MIDI clock in.
 *
 * The app owns the patterns (pattern_t, below) and binds one (eng_bind): the main loop writes it, the render reads it
 * (a byte or a word at a time). eng_render runs in the audio interrupt. */
#pragma once
#include <stdint.h>

#define ENG_SR 44100.0f
#define NINST 8
#define NSTEPS 64
#define NPATTERNS 16
enum { I_KICK, I_SNARE, I_HATS, I_GLITCH, I_PERC, I_BASS, I_PLATE, I_STRING };

/* a knob with named sweetspots (centre 0..127, name), left to right */
#define MACRO_ZONES 6
typedef struct {
    const char *name;
    uint8_t nzones;
    uint8_t centre[MACRO_ZONES];
    const char *zone[MACRO_ZONES];
} macro_t;

typedef struct {
    const char *name;                    /* KICK .. */
    const char *tag;                     /* three letters, for the sliders */
    uint16_t rgb;                        /* its colour (RGB565) */
    macro_t knob[4];                     /* its four sound knobs (K1..K4) */
} inst_t;
extern const inst_t INST[NINST];
extern const macro_t MASS_KNOB, CHAOS_KNOB;
extern const macro_t MASTER_KNOB[4];     /* the FX page: DRIVE, SPACE, PITCH, GLITCH */
extern const char *const WEB_NAME[4];    /* CHAOS's topologies: CHAIN, RING, STAR, MESH */
int eng_topology(int chaos);             /* 0..3 */

/* the ENGINE page (EDIT): each instrument's own effects after its body */
enum { FX_FM, FX_GRAIN, FX_FILTER, FX_CHAOS };
extern const macro_t ENGINE_KNOB[4];     /* FM, GRAIN, FILTER, CHAOS */
extern const macro_t GENERAL_KNOB[4];    /* the GENERAL page (GLO): BPM, SWING, DRIFT, LENGTH */
/* the EXCITE page (ENV): how each body is struck */
enum { EX_TYPE, EX_HARD, EX_POS, EX_BOUNCE };
enum { XT_MALLET, XT_PLUCK, XT_BOW, XT_BRUSH };
extern const macro_t EXCITE_KNOB[4];
static inline int exc_type(int v) { return v < 32 ? XT_MALLET : v < 64 ? XT_PLUCK : v < 96 ? XT_BOW : XT_BRUSH; }
/* the MOTION page (LFO): each instrument's slow movement, in time */
enum { MO_RATE, MO_DEPTH, MO_SHAPE, MO_TARGET };
extern const macro_t MOTION_KNOB[4];     /* (TARGET's zones 0..3: the instrument's own knobs, 4: PITCH) */
/* the WEB page (SEL) */
enum { WB_TENSION, WB_DAMPING, WB_REACH, WB_LINK };
extern const macro_t WEB_KNOB[4];

typedef struct {                         /* an instrument's track in a pattern */
    uint8_t p[4];                        /* its sound: the four knobs, 0..127 */
    uint8_t fx[4];                       /* its ENGINE page: FM, GRAIN, FILTER (64: open), CHAOS */
    uint8_t exc[4];                      /* its EXCITE page: TYPE, HARDNESS, POSITION, BOUNCE (64: as the body has it) */
    uint8_t mot[4];                      /* its MOTION page: RATE, DEPTH, SHAPE, TARGET */
    uint8_t level;                       /* 0..127 */
    uint8_t len;                         /* its own length, 1..64 steps (tracks of different lengths: polymeter) */
    uint8_t link;                        /* how strongly it is tied into the web (WEB page): 0 apart, 64 as is */
    uint8_t rsv;
    uint32_t steps[2], acc[2];           /* bit s of the 64: the step plays / is accented */
} track_t;

typedef struct {                         /* a pattern: six tracks, the web, the master */
    track_t tr[NINST];
    uint8_t mass, chaos;                 /* the macros, 0..127 */
    uint8_t bpm;                         /* 60 .. 187 (the internal clock) */
    uint8_t swing;                       /* 0 .. 127 */
    uint8_t drift;                       /* how far the web pushes the hits off the grid, 0 .. 127 */
    uint8_t drive, space;                /* the master FX: drive, reverb */
    uint8_t pitch;                       /* time in the bodies runs faster or slower: 64 = as tuned, 0 = -12, 127 = +12 */
    uint8_t glitch;                      /* the master's stutter, 0 .. 127 */
    uint8_t web[3];                      /* the WEB page: TENSION, DAMPING, REACH (64: as the web was made) */
} pattern_t;

typedef struct {                         /* a factory pattern, as written in patterns.c */
    const char *name, *genre;
    uint8_t bpm, swing, mass, chaos, drift, drive, space, pitch, glitch;
    uint8_t p[NINST][4];
    uint8_t fx[NINST][4];
    uint8_t level[NINST];
    const char *steps[NINST];            /* 'X' accent, 'x' hit, '.' rest; its length is the track's */
} factory_t;
extern const factory_t FACTORY[NPATTERNS];

static inline int step_on(const track_t *t, int s) { return (t->steps[s >> 5] >> (s & 31) & 1u) != 0; }
static inline int step_acc(const track_t *t, int s) { return (t->acc[s >> 5] >> (s & 31) & 1u) != 0; }

/* the engine itself: dsp/core/CollapseCore.h (one per plugin instance) */
/* the performance pads (PERFORM: the step keys, held) */
enum { P_COLLAPSE, P_ZEROG, P_BLACKHOLE, P_FREEZE, P_REWIND, P_REP8, P_REP16, P_REP32, P_TAPE, P_SWEEP, P_DRIFT,
       P_AVALANCHE, P_UP, P_DOWN, P_BREAK, P_DROP, P_GATE, P_HALF, P_LOFI, P_THROW, P_STUTTER, NPADS };
extern const char *const PAD_NAME[NPADS];
/* MUTATE (PERFORM's knobs): live transformations of the whole pattern, 0 .. 127 each */
enum { MU_ERODE, MU_MORPH, MU_ENTANGLE, MU_RIPPLE };
extern const macro_t MUTATE_KNOB[4];
void factory_load(int i, pattern_t *p);   /* a pattern in its factory state (dsp/patterns.cpp) */
void plugin_voicing(pattern_t *p);      /* the plugin's voicing: more weight in the kick and the bass (dsp/patterns.cpp) */
