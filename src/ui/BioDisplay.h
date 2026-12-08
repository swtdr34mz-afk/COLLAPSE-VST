/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* A display as a civilisation four thousand years on would grow one: not lit pixels but a colony of light-making cells
 * in a wet membrane. Uneven cells (a tissue, not a grid), each one glow; the picture coarse and warm as a 1970s screen.
 * It does not refresh by frames: a new picture spreads from the middle as a heartbeat, cell by cell. The cells remember
 * (an afterglow: what moves leaves a trail), each breathes and flickers a little in its own rhythm, light bleeds through
 * the membrane between them. And it is liquid: it swells toward the one looking, the picture wavers as through water,
 * light runs over it, a meniscus where it meets its rim. The picture is drawn into it in panel units; it comes out as an image to lay over the
 * display's glass (and into the glow). */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <functional>
#include <vector>

namespace cui
{
class BioDisplay
{
public:
    /* the display's shape (panel units): grown, not round; its picture shows through it as through water */
    BioDisplay(const juce::Path &shape, float cell, uint32_t seed)
        : shape(shape), area(shape.getBounds().expanded(2.0f)), cell(cell), seed(seed) {}
    /* draw the picture (in panel units) and grow it into the cells; t: seconds */
    void update(float density, float t, const std::function<void(juce::Graphics &)> &picture);
    const juce::Image &image() const { return out; }
    void drawLight(juce::Graphics &g) const;     /* only its light (for the glow: no membrane over what is under it) */
    juce::Rectangle<float> getArea() const { return area; }
    void draw(juce::Graphics &g) const;          /* (in panel units) */

private:
    void build(float density);
    juce::Path shape;
    juce::Rectangle<float> area;
    float cell;
    uint32_t seed;
    float made = 0.0f;
    int w = 0, h = 0;
    std::vector<int> idx;                        /* each pixel's cell */
    std::vector<float> edge;                     /* 0 at a cell's heart .. 1 at its wall */
    std::vector<float> mask, deep;               /* inside the shape; how far in (its meniscus at the rim) */
    struct Cell {
        float x, y, dist, phase, rate;           /* its heart (px), from the middle (0..1), its own rhythm */
        float r = 0, g = 0, b = 0;               /* what it glows now */
    };
    std::vector<Cell> cells;
    juce::Image content, out, light;
};
} // namespace cui
