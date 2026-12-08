/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's engine: the constant tables, shared by every instance (dsp/core/CollapseCore.h). */
#define KR 6                             /* a head's ring */
#define NW 8                             /* the snare's wires */
#define NP 8                             /* the hats' plate's masses */
#define NS 16                            /* the bass's string's masses */
#define NG 12                            /* the PLATE's modes */
#define NT 12                            /* the STRING's masses */
typedef struct {                         /* a curve: breakpoints (x 0..127, y), x rising, straight lines between */
    uint8_t x;
    float y;
} bp_t;
static const float WIRE_HZ[NW] = {1130.0f, 1370.0f, 1690.0f, 1980.0f, 2410.0f, 2870.0f, 3390.0f, 4120.0f};
static const float PLATE_MIC[NP] = {1.0f, -0.7f, 0.5f, 0.9f, -0.4f, 0.8f, -1.0f, 0.6f};   /* where the mic is */
static const float PLATE_HZ[NP] = {2810.0f, 3360.0f, 4070.0f, 4740.0f, 5390.0f, 6080.0f, 6800.0f, 7760.0f};

/* ----------------------------------------------------------------- PERC --- */
/* RESO's objects: the second and third modes over the first, how long it rings (x DECAY's) */
static const bp_t P_R1[] = {{10, 2.30f}, {50, 1.59f}, {85, 2.76f}, {120, 3.90f}};
static const bp_t P_R2[] = {{10, 4.10f}, {50, 2.14f}, {85, 5.40f}, {120, 6.80f}};
static const bp_t P_RING[] = {{10, 0.35f}, {50, 0.7f}, {85, 1.2f}, {120, 1.6f}};
static const bp_t B_NOTE[] = {{0, 0.0f}, {32, 7.0f}, {64, 12.0f}, {96, 19.0f}, {127, 24.0f}};

/* the knob each instrument's MASS moves: its pitch, its length (and every one's dirt) */
static const uint8_t W_TUNE[NINST] = {0, 0, 0, 1, 0, 255, 0, 255};
static const uint8_t W_DECAY[NINST] = {2, 2, 1, 2, 1, 1, 1, 1};

/* =============================================================== the state === */

/* MORPH: four worlds the sounds go through, after the pattern's own: TOY, GLASS, RUBBER, BRUTAL (each instrument's
 * four knobs there), and what else each world moves: the pitch (semitones), drive, room, bounce */
static const uint8_t WORLD[4][NINST][4] = {
    {{110, 10, 15, 0}, {120, 0, 10, 0}, {127, 5, 127, 0}, {127, 60, 5, 0}, {120, 20, 120, 0}, {127, 15, 0, 0}, {110, 20, 10, 0}, {100, 20, 60, 0}},    /* TOY */
    {{80, 30, 110, 0}, {90, 0, 120, 0}, {90, 110, 127, 0}, {40, 85, 127, 0}, {90, 120, 127, 0}, {64, 120, 0, 0}, {100, 90, 30, 0}, {90, 90, 127, 0}},   /* GLASS */
    {{20, 127, 60, 20}, {10, 10, 40, 30}, {20, 30, 64, 20}, {10, 30, 90, 0}, {15, 60, 50, 20}, {0, 60, 127, 60}, {10, 60, 100, 20}, {20, 70, 10, 40}},  /* RUBBER */
    {{60, 120, 50, 127}, {40, 127, 60, 127}, {60, 50, 20, 127}, {80, 115, 40, 127}, {40, 50, 100, 127}, {0, 110, 96, 127}, {30, 100, 127, 127}, {40, 100, 60, 127}},   /* BRUTAL */
};
static const float W_SEMI[5] = {0.0f, 7.0f, 3.0f, -5.0f, -3.0f};
static const float W_DRIVE[5] = {0.0f, 0.0f, 0.0f, 20.0f, 100.0f};
static const float W_SPACE[5] = {0.0f, 0.0f, 70.0f, 15.0f, 0.0f};
static const float W_BOUNCE[5] = {0.0f, 20.0f, 0.0f, 100.0f, 30.0f};

/* ENTANGLE: which body plays instrument t's hit: its own, its partner's (KICK-BASS, SNARE-PERC, HATS-GLITCH, PLATE-STRING), the
 * next one's, or any (by chance, more the further it is turned) */
static const uint8_t PARTNER[NINST] = {I_BASS, I_PERC, I_GLITCH, I_HATS, I_SNARE, I_KICK, I_STRING, I_PLATE};

static const float PAN[NINST] = {0.0f, 0.05f, 0.3f, -0.35f, 0.25f, 0.0f, -0.2f, 0.35f};
static const float SEND[NINST] = {0.0f, 0.35f, 0.12f, 0.4f, 0.45f, 0.0f, 0.35f, 0.3f};
static const float TRIM[NINST] = {0.95f, 0.8f, 1.05f, 1.25f, 0.6f, 1.0f, 0.8f, 0.9f};

/* THE WEB AT THE SAMPLE RATE: each body is pushed by the sound of the bodies tied to it (CHAOS's topology: wtie),
 * scaled by how easily it moves (SENS). A body rendered earlier on the same core pushes with this block's sound; the
 * others (the other core, or later) with the last block's (the plugin renders on one core, in the FM-1's order: the same ties, the same delays) (2.9 ms later: a tie of a few milliseconds' delay). */
static const float SENS[NINST] = {0.25f, 0.3f, 1.5f, 1.2f, 0.6f, 0.4f, 0.8f, 0.5f};
static const uint8_t CORE_OF[NINST] = {0, 0, 1, 0, 1, 1, 0, 1};
static const uint8_t ORDER[NINST] = {0, 1, 4, 2, 3, 5, 6, 7};
/* the pushes go one way only, from the kick outward: a body never pushes one that pushes it back (no loop: the web
 * can shake as hard as CHAOS likes, it can never run away) */
static const uint8_t RANK[NINST] = {0, 1, 3, 4, 2, 5, 6, 7};

/* the PLATE: a free plate's modes over its first, and where the microphone hears each; the STRING's notes */
static const float PG_RATIO[NG] = {1.0f, 1.73f, 2.33f, 2.95f, 3.53f, 3.91f, 4.42f, 5.22f, 5.80f, 6.71f, 7.36f, 8.18f};
static const float PG_MIC[NG] = {1.0f, -0.8f, 0.7f, 0.6f, -0.6f, 0.5f, -0.5f, 0.45f, -0.4f, 0.35f, 0.3f, -0.3f};
static const bp_t S_NOTE[] = {{0, 0.0f}, {32, 7.0f}, {64, 12.0f}, {96, 19.0f}, {127, 24.0f}};
