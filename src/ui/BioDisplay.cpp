/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "BioDisplay.h"
#include "Organic.h"
#include <cmath>
#include "../../common/SwtdPicture.h"

namespace cui
{
void BioDisplay::build(float d)
{
    made = d;
    w = std::max(4, (int)std::ceil(area.getWidth() * d));
    h = std::max(4, (int)std::ceil(area.getHeight() * d));
    const float cp = cell * d, rowH = cp * 0.866f;
    const int cols = (int)(w / cp) + 3, rows = (int)(h / rowH) + 3;
    cells.clear();
    uint32_t s = seed * 2654435761u + 7u;
    auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            Cell e;
            e.x = ((float)c - 1.0f + ((r & 1) ? 0.5f : 0.0f)) * cp + (rnd() - 0.5f) * 0.7f * cp;
            e.y = ((float)r - 1.0f) * rowH + (rnd() - 0.5f) * 0.7f * rowH;
            const float dx = e.x / (float)w - 0.5f, dy = e.y / (float)h - 0.5f;
            e.dist = std::sqrt(dx * dx + dy * dy) * 2.0f;
            e.phase = rnd() * 6.283f;
            e.rate = 0.7f + 2.6f * rnd();
            cells.push_back(e);
        }
    idx.assign((size_t)(w * h), 0);
    edge.assign((size_t)(w * h), 1.0f);
    organic::parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const int r0 = (int)((float)y / rowH) + 1, c0 = (int)((float)x / cp) + 1;
            float d1 = 1e9f, d2 = 1e9f;
            int best = 0;
            for (int r = r0 - 2; r <= r0 + 2; ++r)
                for (int c = c0 - 2; c <= c0 + 2; ++c) {
                    if (r < 0 || c < 0 || r >= rows || c >= cols)
                        continue;
                    const int i = r * cols + c;
                    const float dx = cells[(size_t)i].x - (float)x, dy = cells[(size_t)i].y - (float)y, dd = dx * dx + dy * dy;
                    if (dd < d1) {
                        d2 = d1;
                        d1 = dd;
                        best = i;
                    } else if (dd < d2) {
                        d2 = dd;
                    }
                }
            idx[(size_t)(y * w + x)] = best;
            const float a = std::sqrt(d1), b = std::sqrt(d2);
            edge[(size_t)(y * w + x)] = juce::jlimit(0.0f, 1.0f, 1.0f - (b - a) / (cp * 0.55f));
        }
    });
    {   /* the shape, and how deep inside it each pixel is (a soft edge: the meniscus) */
        juce::Image m = swtd::picture(juce::Image::SingleChannel, w, h, true);
        {
            juce::Graphics g(m);
            g.addTransform(juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(d));
            g.setColour(juce::Colours::white);
            g.fillPath(shape);
        }
        mask.assign((size_t)(w * h), 0.0f);
        juce::Image::BitmapData bd(m, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                mask[(size_t)(y * w + x)] = bd.getPixelColour(x, y).getFloatAlpha();
        deep = mask;
        const int r = std::max(1, (int)(5.0f * d));
        std::vector<float> tmp(deep.size());
        for (int pass = 0; pass < 2; ++pass) {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    float a = 0;
                    for (int k = -r; k <= r; ++k)
                        a += deep[(size_t)(y * w + juce::jlimit(0, w - 1, x + k))];
                    tmp[(size_t)(y * w + x)] = a / (float)(2 * r + 1);
                }
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    float a = 0;
                    for (int k = -r; k <= r; ++k)
                        a += tmp[(size_t)(juce::jlimit(0, h - 1, y + k) * w + x)];
                    deep[(size_t)(y * w + x)] = a / (float)(2 * r + 1);
                }
        }
    }
    content = swtd::picture(juce::Image::ARGB, w, h, true);
    out = swtd::picture(juce::Image::ARGB, w, h, true);
    light = swtd::picture(juce::Image::ARGB, w, h, true);
}

void BioDisplay::update(float d, float t, const std::function<void(juce::Graphics &)> &picture)
{
    if (std::abs(d - made) > 0.001f || out.isNull())
        build(d);
    content.clear(content.getBounds());
    {
        juce::Graphics g(content);
        g.addTransform(juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(d));
        picture(g);
    }
    /* the cells: what is under each heart; brighter at once, darker only as the heartbeat passes (and slowly) */
    const float period = 0.55f, beat = t / period;
    {   /* each cell takes what lies under it (its brightest and its mean: thin strokes still light a cell) */
        juce::Image::BitmapData src(content, juce::Image::BitmapData::readOnly);
        const size_t n = cells.size();
        std::vector<float> sr(n, 0.0f), sg(n, 0.0f), sb(n, 0.0f), mr(n, 0.0f), mg(n, 0.0f), mb(n, 0.0f), cnt(n, 0.0f);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t k = (size_t)idx[(size_t)(y * w + x)];
                const auto *p = src.getPixelPointer(x, y);   /* premultiplied ARGB: b, g, r, a */
                const float b = p[0] / 255.0f, g = p[1] / 255.0f, r = p[2] / 255.0f;
                sr[k] += r, sg[k] += g, sb[k] += b, cnt[k] += 1.0f;
                mr[k] = std::max(mr[k], r), mg[k] = std::max(mg[k], g), mb[k] = std::max(mb[k], b);
            }
        for (size_t k = 0; k < n; ++k) {
            auto &c = cells[k];
            const float q = cnt[k] > 0.0f ? 1.0f / cnt[k] : 0.0f;
            const float r = 0.5f * mr[k] + 0.5f * sr[k] * q, g = 0.5f * mg[k] + 0.5f * sg[k] * q, b = 0.5f * mb[k] + 0.5f * sb[k] * q;
            const float wave = beat - c.dist * 0.8f, front = wave - std::floor(wave);   /* the heartbeat's ring */
            const bool passing = front < 0.12f;
            const float keep = passing ? 0.55f : 0.965f;                                   /* the afterglow */
            c.r = std::max(r, c.r * keep);
            c.g = std::max(g, c.g * keep);
            c.b = std::max(b, c.b * keep);
            if (passing) {                       /* the wave itself: a faint swell of light */
                c.r += 0.010f, c.g += 0.05f, c.b += 0.045f;
            }
        }
    }
    juce::Image::BitmapData dst(out, juce::Image::BitmapData::writeOnly), lit(light, juce::Image::BitmapData::writeOnly);
    const float cx = (float)w * 0.5f, cy = (float)h * 0.5f, A = 1.9f * made;   /* (the water's waver, px) */
    organic::parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const size_t i0 = (size_t)(y * w + x);
            const float shp = mask[i0];
            if (shp <= 0.0f) {
                dst.setPixelColour(x, y, juce::Colours::transparentBlack);
                lit.setPixelColour(x, y, juce::Colours::transparentBlack);
                continue;
            }
            const float fx = (float)x / made, fy = (float)y / made;   /* (units: the same water at every size) */
            /* swelling toward the eye: the middle magnified; the water wavering over it */
            const float dxc = ((float)x - cx) / cx, dyc = ((float)y - cy) / cy, rr2 = juce::jmin(1.0f, dxc * dxc + dyc * dyc);
            const float mag = 1.0f - 0.07f * (1.0f - rr2) * deep[i0];
            const float wx = 0.25f * std::sin(0.03f * fy + t * 0.5f), wy = 0.25f * std::sin(0.028f * fx - t * 0.4f);   /* (barely: a living thing, still) */
            const int sx = juce::jlimit(0, w - 1, (int)(cx + ((float)x - cx) * mag + A * wx * deep[i0]));
            const int sy = juce::jlimit(0, h - 1, (int)(cy + ((float)y - cy) * mag + A * wy * deep[i0]));
            const size_t i = (size_t)(sy * w + sx);
            const auto &c = cells[(size_t)idx[i]];
            const float e = edge[i], flick = 0.82f + 0.18f * std::sin(t * c.rate * 3.0f + c.phase);
            const float heart = (1.0f - e * e) * 0.9f + 0.1f, core = std::pow(1.0f - e, 4.0f) * 0.45f;
            /* the membrane between the cells: dark, wet, a little of their light bleeding into it */
            const float m = 0.02f + 0.04f * organic::vnoise(fx * 0.5f, fy * 0.5f, seed);
            float r = 0.006f + m * 0.15f + (c.r * heart + c.r * core) * flick;
            float g = 0.022f + m * 0.9f + (c.g * heart + c.g * core) * flick;
            float b = 0.012f + m * 0.35f + (c.b * heart + c.b * core) * flick;
            const float lum = juce::jmax(r, g, b);
            r += 0.12f * lum * e, g += 0.12f * lum * e, b += 0.12f * lum * e;
            /* light running over the water (caustics), the lamp in its bulge, the meniscus at its rim */
            /* depth: plankton drifting deep under the picture, the grain of a film */
            const float pl = organic::vnoise(fx * 0.22f + t * 0.15f, fy * 0.22f - t * 0.1f, seed + 3u);
            const float caust = std::pow(juce::jmax(0.0f, pl - 0.72f) * 3.5f, 3.0f) * 0.25f * deep[i0];
            const uint32_t hsh = (uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663) ^ (uint32_t)(t * 30.0f) * 83492791u;
            const float grain = ((float)(hsh % 1000u) / 1000.0f - 0.5f) * 0.035f;
            const float hx = cx * (1.45f + 0.05f * std::sin(t * 0.5f)), hy = cy * (0.42f + 0.04f * std::sin(t * 0.37f));
            const float sd2 = (((float)x - hx) * ((float)x - hx) + ((float)y - hy) * ((float)y - hy)) / (cx * cx * 0.05f);
            const float lamp = std::exp(-sd2) * 0.22f * deep[i0];
            const float rim = juce::jlimit(0.0f, 1.0f, (0.85f - deep[i0]) * 2.0f);   /* the meniscus: darker, a lit lip */
            const float lip = rim * juce::jmax(0.0f, -dxc * 0.5f - dyc * 0.8f);
            /* the metal lip's shadow over the glass (from the upper left, as the key light falls) */
            const float shade = juce::jlimit(0.0f, 1.0f, (0.9f - deep[i0]) * 1.6f) * (0.6f + 0.4f * juce::jmax(0.0f, -dxc - dyc));
            r = r * (1.0f - 0.7f * rim - 0.4f * shade) + caust * 0.25f + lamp * 0.6f + lip * 0.06f + grain;
            g = g * (1.0f - 0.7f * rim - 0.4f * shade) + caust * 1.0f + lamp * 0.7f + lip * 0.12f + grain;
            b = b * (1.0f - 0.7f * rim - 0.4f * shade) + caust * 0.35f + lamp * 0.7f + lip * 0.10f + grain;
            const juce::Colour col((juce::uint8)juce::jlimit(0, 255, (int)(r * 255)), (juce::uint8)juce::jlimit(0, 255, (int)(g * 255)),
                                   (juce::uint8)juce::jlimit(0, 255, (int)(b * 255)));
            dst.setPixelColour(x, y, col.withAlpha(shp));
            {   /* the light alone: its colour, as opaque as it is bright */
                const float lr = (c.r * heart) * flick, lg = (c.g * heart) * flick, lb = (c.b * heart) * flick;
                const float a = juce::jlimit(0.0f, 1.0f, juce::jmax(lr, lg, lb)) * shp;
                auto *qp = lit.getPixelPointer(x, y);
                qp[0] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lb, a) * 255));
                qp[1] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lg, a) * 255));
                qp[2] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lr, a) * 255));
                qp[3] = (juce::uint8)juce::jlimit(0, 255, (int)(a * 255));
            }
        }
    });
}

void BioDisplay::drawLight(juce::Graphics &g) const
{
    if (!light.isNull())
        g.drawImageTransformed(light, juce::AffineTransform::scale(1.0f / made).translated(area.getX(), area.getY()));
}

void BioDisplay::draw(juce::Graphics &g) const
{
    if (!out.isNull())
        g.drawImageTransformed(out, juce::AffineTransform::scale(1.0f / made).translated(area.getX(), area.getY()));
}
} // namespace cui
