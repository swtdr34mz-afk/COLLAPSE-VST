/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "BioDisplay.h"
#include "Organic.h"
#include <cmath>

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
    content = juce::Image(juce::Image::ARGB, w, h, true);
    out = juce::Image(juce::Image::ARGB, w, h, true);
    light = juce::Image(juce::Image::ARGB, w, h, true);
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
    const float cx = (float)w * 0.5f, cy = (float)h * 0.5f;
    organic::parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            float shape = 1.0f;
            if (round) {
                const float dx = ((float)x + 0.5f - cx) / cx, dy = ((float)y + 0.5f - cy) / cy, rr = std::sqrt(dx * dx + dy * dy);
                shape = juce::jlimit(0.0f, 1.0f, (1.0f - rr) * cx);
            } else {
                const float rad = (float)h * 0.5f, ax = std::max(0.0f, std::abs((float)x + 0.5f - cx) - (cx - rad));
                const float dy = (float)y + 0.5f - cy, rr = std::sqrt(ax * ax + dy * dy);
                shape = juce::jlimit(0.0f, 1.0f, rad - rr);
            }
            if (shape <= 0.0f) {
                dst.setPixelColour(x, y, juce::Colours::transparentBlack);
                lit.setPixelColour(x, y, juce::Colours::transparentBlack);
                continue;
            }
            const size_t i = (size_t)(y * w + x);
            const auto &c = cells[(size_t)idx[i]];
            const float e = edge[i], flick = 0.82f + 0.18f * std::sin(t * c.rate * 3.0f + c.phase);
            const float heart = (1.0f - e * e) * 0.9f + 0.1f, core = std::pow(1.0f - e, 4.0f) * 0.45f;
            /* the membrane between the cells: dark, wet, a little of their light bleeding into it */
            const float m = 0.02f + 0.04f * organic::vnoise((float)x * 0.06f, (float)y * 0.06f, seed);
            float r = 0.01f + m * 0.3f + (c.r * heart + c.r * core) * flick;
            float g = 0.03f + m + (c.g * heart + c.g * core) * flick;
            float b = 0.035f + m + (c.b * heart + c.b * core) * flick;
            const float lum = juce::jmax(r, g, b);
            r += 0.12f * lum * e, g += 0.12f * lum * e, b += 0.12f * lum * e;   /* (the light in the walls) */
            const juce::Colour col((juce::uint8)juce::jlimit(0, 255, (int)(r * 255)), (juce::uint8)juce::jlimit(0, 255, (int)(g * 255)),
                                   (juce::uint8)juce::jlimit(0, 255, (int)(b * 255)));
            dst.setPixelColour(x, y, col.withAlpha(shape));
            {   /* the light alone: its colour, as opaque as it is bright */
                const float lr = (c.r * heart) * flick, lg = (c.g * heart) * flick, lb = (c.b * heart) * flick;
                const float a = juce::jlimit(0.0f, 1.0f, juce::jmax(lr, lg, lb)) * shape;
                auto *q = lit.getPixelPointer(x, y);
                q[0] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lb, a) * 255));
                q[1] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lg, a) * 255));
                q[2] = (juce::uint8)juce::jlimit(0, 255, (int)(juce::jmin(lr, a) * 255));
                q[3] = (juce::uint8)juce::jlimit(0, 255, (int)(a * 255));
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
