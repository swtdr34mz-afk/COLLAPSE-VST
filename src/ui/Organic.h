/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The flesh of the machine, pixel by pixel. A height field (the modules' shapes rounded off, the ribs and knuckles
 * raised, the wells sunk, a skin of chitin wrinkles, veins and pores over all of it, wet slime gathered at the joints
 * and dripping from the lower edges) lit as a wet, dark mirror: a key light from the upper left, a lamp to the upper
 * right whose reflection only catches here and there, the alien room's teal in the grazing angles, the crevices
 * darkened. And the organic controls: knobs that are seed pods and eyes, pads that are membranes with a light inside,
 * no two alike (each from its own seed). And the glow: lights blurred into a halo. All in units scaled by sc; the
 * same seed, the same flesh, each time. */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <functional>
#include <vector>

namespace cui
{
namespace organic
{
/* noise (0..1 / -1..1), from a seed */
float vnoise(float x, float y, uint32_t seed);
float fbm(float x, float y, int oct, uint32_t seed);

/* rows shared out over the computer's cores */
void parallelRows(int rows, const std::function<void(int)> &row);

/* where the masks say: body (the machine), raised (ribs, knuckles, teeth), recess (wells, sockets); keep: the controls'
 * places (no slime, no deep wrinkles there). Lights the albedo (the vector drawing) as wet alien flesh. */
struct Masks {
    juce::Image body, raised, recess, keep;      /* single channel, the albedo's size */
    juce::Image light;                           /* where light comes from inside (the displays, the veins): it shines into the metal */
    std::vector<juce::Point<float>> slimeAt;     /* where slime gathers (units): joints, lower edges */
    std::vector<std::pair<juce::Point<float>, juce::Point<float>>> strands;   /* threads of slime hanging between two points */
};
void shade(juce::Image &albedo, const Masks &m, float sc, uint32_t seed);

/* a knob: style 0 a pale bone pod, 1 a dark wet eye; radius r units, its image (r + margin) * 2 * sc square */
juce::Image knob(float r, int style, uint32_t seed, float sc);
float knobMargin(float r);
/* a membrane pad (round, or a capsule w x h): translucent in the middle (a light under it shows through) */
juce::Image pod(float w, float h, uint32_t seed, float sc, juce::Colour tint);

/* the glow: an ARGB image blurred in place (a few box passes, radius px) */
void blur(juce::Image &img, int radius, int passes = 3);
} // namespace organic
} // namespace cui
