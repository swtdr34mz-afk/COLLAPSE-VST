/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's materials and its still parts. Smoked chrome (a dark mirror: the room black, the lamp a few hard
 * streaks), bone-like ribs and knuckles where the modules grow together, cables and sinews between them, dark glass,
 * a ribbed hull behind it all. Light: a key light from the upper left, a lamp to the upper right whose reflection only
 * shows here and there. Wear: fine scratches on the chrome, dust in the grooves (never over a control). Every
 * imperfection comes from a seed: the same each time the panel opens.
 * Held by each open panel through a juce::SharedResourcePointer (the fonts are let go with the last window). */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace cui
{
/* the palette: teal light, amber for what is active, the LCD's glow */
namespace col
{
/* (laser green the light of it all, cyan what is active now - the names kept: 'teal' the green, 'amber' the cyan;
 * never pink, never purple) */
const juce::Colour teal{0xff8cff2e}, tealDim{0xff2e8a14}, amber{0xff35f2ff}, red{0xffff5a2a}, lcd{0xff052a06},
    ink{0xffb6ff62}, label{0xffd4f0c4}, labelDim{0xff86a07a};   /* (toxic acid green, cyan only for the one active thing) */
}

/* where the modules sit (units) */
namespace geo
{
constexpr float LX = 330.0f, LY = 305.0f, LR = 250.0f, LCD_R = 186.0f;    /* the lens */
constexpr float TX = 112.0f, TY = 96.0f, TR = 84.0f;                        /* the transport cluster */
constexpr float MX = 548.0f, MY = 478.0f, MR = 60.0f;                       /* MASS */
constexpr float CX = 448.0f, CY = 586.0f, CR = 42.0f;                       /* CHAOS */
const juce::Rectangle<float> POD{700.0f, 140.0f, 710.0f, 440.0f}, SEQ{40.0f, 640.0f, 1380.0f, 235.0f};
} // namespace geo

class Look
{
public:
    Look();
    juce::Font font(float size, bool bold = true) const;

    /* the still panel at sc pixels a unit (1440 x 900 units) */
    juce::Image renderBackground(float sc) const;

    /* the shapes the panel uses again in its moving parts */
    juce::Path lensBody, armPath, podPath, seqPath, clusterPath;
    juce::Path lcdPath, tabPath, patPath, fieldPath;   /* the windows: grown, never round */
    juce::Path dispPath;                                /* the lens's living glass, inside its metal lip */
    std::vector<std::pair<juce::Path, float>> veinTree; /* light veins branching out of the lens, as a tree grows */
    /* a shape grown out of a drawn one: its outline pushed in and out (amp units), a seed for each */
    static juce::Path organify(const juce::Path &p, float amp, uint32_t seed);
    std::vector<juce::Path> veins;               /* channels the light pulses along */

    /* materials (in units, the graphics context already scaled) */
    static void smokedChrome(juce::Graphics &g, const juce::Path &p, juce::Rectangle<float> b, float bright = 1.0f);
    static void ribs(juce::Graphics &g, const juce::Path &along, float width, float spacing, float t0, float t1);
    static void cable(juce::Graphics &g, juce::Point<float> a, juce::Point<float> c1, juce::Point<float> c2,
                      juce::Point<float> b, float thick, juce::Colour tint);
    static void knuckle(juce::Graphics &g, juce::Point<float> c, float rx, float ry, float angle);
    static void socket(juce::Graphics &g, juce::Point<float> c, float r);   /* a recess a knob or pad sits in */
    static void well(juce::Graphics &g, const juce::Path &p);               /* a dark glass well (LCD) */

private:
    juce::Typeface::Ptr bold, semi;
};
} // namespace cui
