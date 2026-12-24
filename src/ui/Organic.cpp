/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "Organic.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include "../../common/SwtdPicture.h"

namespace cui
{
namespace organic
{
/* ------------------------------------------------------------------ noise --- */
static inline uint32_t hash(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float h01(int x, int y, uint32_t s) { return (float)(hash(x, y, s) & 0xffffu) / 65535.0f; }

float vnoise(float x, float y, uint32_t s)
{
    const int xi = (int)std::floor(x), yi = (int)std::floor(y);
    const float fx = x - (float)xi, fy = y - (float)yi;
    const float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    const float a = h01(xi, yi, s), b = h01(xi + 1, yi, s), c = h01(xi, yi + 1, s), d = h01(xi + 1, yi + 1, s);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
float fbm(float x, float y, int oct, uint32_t s)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vnoise(x, y, s + (uint32_t)i * 101u);
        norm += amp;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f - 9.7f;
        amp *= 0.5f;
    }
    return sum / norm;
}
static inline float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

void parallelRows(int rows, const std::function<void(int)> &row)
{
    const int n = (int)juce::jlimit(1u, 16u, std::thread::hardware_concurrency());
    std::atomic<int> next{0};
    auto work = [&] {
        for (int y; (y = next.fetch_add(8)) < rows;)
            for (int k = y; k < juce::jmin(rows, y + 8); ++k)
                row(k);
    };
    std::vector<std::thread> t;
    for (int i = 1; i < n; ++i)
        t.emplace_back(work);
    work();
    for (auto &th : t)
        th.join();
}

/* a float field, blurred (three box passes: near a gaussian) */
static void blurF(std::vector<float> &f, int w, int h, int r)
{
    if (r < 1)
        return;
    std::vector<float> tmp((size_t)(w * h));
    for (int pass = 0; pass < 3; ++pass) {
        parallelRows(h, [&](int y) {
            const float *s = &f[(size_t)(y * w)];
            float *d = &tmp[(size_t)(y * w)], acc = 0.0f;
            for (int x = -r; x <= r; ++x)
                acc += s[std::clamp(x, 0, w - 1)];
            for (int x = 0; x < w; ++x) {
                d[x] = acc / (float)(2 * r + 1);
                acc += s[std::min(x + r + 1, w - 1)] - s[std::max(x - r, 0)];
            }
        });
        parallelRows(w, [&](int x) {
            float acc = 0.0f;
            for (int y = -r; y <= r; ++y)
                acc += tmp[(size_t)(std::clamp(y, 0, h - 1) * w + x)];
            for (int y = 0; y < h; ++y) {
                f[(size_t)(y * w + x)] = acc / (float)(2 * r + 1);
                acc += tmp[(size_t)(std::min(y + r + 1, h - 1) * w + x)] - tmp[(size_t)(std::max(y - r, 0) * w + x)];
            }
        });
    }
}

static std::vector<float> field(const juce::Image &m)
{
    std::vector<float> f((size_t)(m.getWidth() * m.getHeight()), 0.0f);
    if (m.isNull())
        return f;
    juce::Image::BitmapData bd(m, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < m.getHeight(); ++y)
        for (int x = 0; x < m.getWidth(); ++x)
            f[(size_t)(y * m.getWidth() + x)] = (float)bd.getPixelColour(x, y).getAlpha() / 255.0f;
    return f;
}

/* the light, the same everywhere: key from the upper left, the lamp to the upper right (in units, the panel's) */
struct Light {
    float kx = -0.45f, ky = -0.62f, kz = 0.64f;
    float lx = 1250.0f, ly = -180.0f, lz = 520.0f;
};
static inline void norm3(float &x, float &y, float &z)
{
    const float l = 1.0f / std::sqrt(x * x + y * y + z * z + 1e-12f);
    x *= l, y *= l, z *= l;
}

/* one shaded pixel: albedo a (0..1), normal n, at units (u, v); gloss, spec, slime 0..1, ao */
static inline void lightPixel(float &r, float &g, float &b, float nx, float ny, float nz, float u, float v, float gloss,
                              float spec, float slime, float ao, float env)
{
    static const Light L;
    float kx = L.kx, ky = L.ky, kz = L.kz;
    norm3(kx, ky, kz);
    const float dif = std::max(0.0f, nx * kx + ny * ky + nz * kz);
    float hx = kx, hy = ky, hz = kz + 1.0f;
    norm3(hx, hy, hz);
    const float s1 = std::pow(std::max(0.0f, nx * hx + ny * hy + nz * hz), gloss * 0.5f) * 0.35f;
    float lx = L.lx - u, ly = L.ly - v, lz = L.lz;
    norm3(lx, ly, lz);
    float qx = lx, qy = ly, qz = lz + 1.0f;
    norm3(qx, qy, qz);
    const float s2 = std::pow(std::max(0.0f, nx * qx + ny * qy + nz * qz), gloss) * 1.6f;
    const float fr = std::pow(1.0f - std::clamp(nz, 0.0f, 1.0f), 3.0f) * env;
    /* slime: tinted, translucent, glossier */
    r = r * (1.0f - 0.6f * slime) + 0.10f * slime;      /* (slime: toxic acid green, lit from inside) */
    g = g * (1.0f - 0.6f * slime) + 0.42f * slime;
    b = b * (1.0f - 0.6f * slime) + 0.04f * slime;
    const float lit = (0.28f + 0.9f * dif) * ao;
    const float sp = (s1 + s2) * spec;
    r = r * lit + sp * 0.95f + fr * 0.10f + 0.06f * slime;
    g = g * lit + sp * 1.00f + fr * 0.55f + 0.30f * slime;
    b = b * lit + sp * 1.00f + fr * 0.20f + 0.02f * slime;
}

/* liquid chrome: what a mirror-wet surface shows of the room - two soft boxes above, a window right, a horizon,
 * and the acid's green light coming up from below. Returns the reflected colour for normal n. */
static inline void chromeEnv(float nx, float ny, float nz, float &r, float &g, float &b)
{
    const float rx = 2.0f * nz * nx, ry = 2.0f * nz * ny;
    auto sq = [](float a) { return a * a; };
    const float top = std::exp(-sq((ry + 0.62f) / 0.15f)) * (0.55f + 0.45f * std::exp(-sq(rx / 0.45f)));
    const float key = std::exp(-sq((rx + 0.46f) / 0.13f) - sq((ry + 0.22f) / 0.32f));
    const float win = std::exp(-sq((rx - 0.64f) / 0.09f) - sq((ry + 0.05f) / 0.42f));
    const float hor = std::exp(-sq((ry - 0.06f) / 0.06f)) * 0.30f;
    const float low = std::clamp(ry * 1.3f, 0.0f, 1.0f);
    const float w = 1.45f * top + 1.05f * key + 0.75f * win + hor;
    r = 0.015f + w * 0.90f + low * 0.10f;
    g = 0.022f + w * 0.97f + low * 0.62f;
    b = 0.020f + w * 0.93f + low * 0.08f;
}

static inline juce::uint8 to8(float x) { return (juce::uint8)std::clamp((int)(x * 255.0f + 0.5f), 0, 255); }

void shade(juce::Image &albedo, const Masks &m, float sc, uint32_t seed)
{
    const int w = albedo.getWidth(), h = albedo.getHeight();
    auto body = field(m.body), raised = field(m.raised), recess = field(m.recess), keep = field(m.keep);
    auto bodyB = body, raisedB = raised, recessB = recess;
    blurF(bodyB, w, h, std::max(1, (int)(3.0f * sc)));
    blurF(raisedB, w, h, std::max(1, (int)(1.2f * sc)));
    blurF(recessB, w, h, std::max(1, (int)(1.5f * sc)));
    blurF(keep, w, h, std::max(1, (int)(2.0f * sc)));

    /* the light from inside (the displays, the veins), spread into the metal round it */
    std::vector<float> inner = field(m.light);
    blurF(inner, w, h, std::max(2, (int)(16.0f * sc)));

    /* the slime: blobs at the joints and the lower edges, drips hanging from them; never on a control */
    std::vector<float> slime((size_t)(w * h), 0.0f);
    {
        uint32_t s = seed * 747796405u + 1u;
        auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
        auto blobAt = [&](float cx, float cy, float rx, float ry, float amp, bool anywhere) {
            const int x0 = std::max(0, (int)((cx - rx) * sc)), x1 = std::min(w - 1, (int)((cx + rx) * sc) + 1);
            const int y0 = std::max(0, (int)((cy - ry) * sc)), y1 = std::min(h - 1, (int)((cy + ry) * sc) + 1);
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float dx = ((float)x / sc - cx) / rx, dy = ((float)y / sc - cy) / ry, d2 = dx * dx + dy * dy;
                    if (d2 < 1.0f) {
                        const size_t i = (size_t)(y * w + x);
                        if (keep[i] > 0.05f || (!anywhere && body[i] < 0.5f))
                            continue;
                        slime[i] = std::max(slime[i], amp * std::pow(1.0f - d2, 1.4f));
                    }
                }
        };
        auto blob = [&](float cx, float cy, float rx, float ry, float amp) { blobAt(cx, cy, rx, ry, amp, false); };
        auto blobAny = [&](float cx, float cy, float rx, float ry, float amp) { blobAt(cx, cy, rx, ry, amp, true); };
        for (const auto &st : m.strands) {      /* a thread sagging between two points, thicker where it gathers */
            const auto p0 = st.first, p1 = st.second;
            const float len = p0.getDistanceFrom(p1), sag = 0.18f * len;
            for (float t = 0.0f; t <= 1.0f; t += 1.0f / std::max(8.0f, len)) {
                const float x = p0.x + (p1.x - p0.x) * t, y = p0.y + (p1.y - p0.y) * t + sag * 4.0f * t * (1.0f - t);
                const float th = 1.8f + 2.6f * std::pow(std::fabs(t - 0.5f) * 2.0f, 3.0f) + 1.4f * std::exp(-std::pow((t - 0.55f) / 0.06f, 2.0f));
                blobAny(x, y, th, th, 0.35f);
            }
        }
        for (const auto &a : m.slimeAt) {
            const int n = 5 + (int)(rnd() * 8.0f);
            for (int k = 0; k < n; ++k) {
                const float r = 2.0f + 10.0f * rnd() * rnd();
                blob(a.x + (rnd() - 0.5f) * 30.0f, a.y + (rnd() - 0.5f) * 14.0f, r * 1.3f, r, 0.45f);
            }
        }
    }

    /* where the metal melts: patches of liquid chrome, smooth and flowing, never on a control */
    std::vector<float> melt((size_t)(w * h), 0.0f);
    parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)(y * w + x);
            const float u = (float)x / sc, v = (float)y / sc;
            melt[i] = smooth(0.50f, 0.66f, fbm(u * 0.0045f + 1.3f, v * 0.0060f, 3, seed + 91)) * body[i]
                      * (1.0f - std::min(1.0f, keep[i] * 1.5f));
        }
    });
    blurF(melt, w, h, std::max(1, (int)(2.0f * sc)));
    /* (the drips are alive: the panel draws them moving, Panel::drawDrips) */

    /* the height: shapes, ribs, wells, the skin (wrinkled, pitted, dented; flowing where it melts), the slime */
    std::vector<float> H((size_t)(w * h));
    parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)(y * w + x);
            const float u = (float)x / sc, v = (float)y / sc;
            const float wx = fbm(u * 0.010f, v * 0.010f, 3, seed + 11), wy = fbm(u * 0.010f + 5.2f, v * 0.010f, 3, seed + 23);
            const float qx = u * 0.030f + 4.0f * wx, qy = v * 0.030f + 4.0f * wy;
            float ridge = 1.0f - std::fabs(2.0f * fbm(qx, qy, 4, seed + 37) - 1.0f);
            ridge = ridge * ridge * ridge * ridge * ridge * ridge;
            const float pore = smooth(0.80f, 0.95f, vnoise(u * 0.55f, v * 0.55f, seed + 51));
            const float fine = fbm(u * 0.14f, v * 0.14f, 2, seed + 63);
            const float corr = smooth(0.52f, 0.78f, fbm(u * 0.33f, v * 0.33f, 3, seed + 71));     /* corrosion pits */
            const float dent = fbm(u * 0.045f, v * 0.045f, 3, seed + 83) - 0.5f;                    /* dents, bulges */
            const float mt = melt[i];
            const float flow = fbm(u * 0.035f, v * 0.008f, 3, seed + 97);                         /* runs, downwards */
            const float rough = (0.025f * ridge - 0.012f * pore - 0.012f * corr + 0.004f * fine + 0.16f * dent)   /* (liquid: smooth swells, not grain) */
                                * (1.0f - 0.85f * std::min(1.0f, keep[i] * 2.0f));
            const float fib = std::pow(1.0f - std::fabs(2.0f * fbm(u * 0.09f + 2.0f * flow, v * 0.02f, 3, seed + 101) - 1.0f), 9.0f);
            const float bub = smooth(0.80f, 0.96f, vnoise(u * 0.28f, v * 0.28f, seed + 107));
            const float crust = smooth(0.55f, 0.72f, fbm(u * 0.05f, v * 0.05f, 3, seed + 113));
            const float det = rough * (1.0f - mt) + mt * (0.10f * flow + 0.10f + 0.07f * fib + 0.05f * bub + crust * 0.6f * rough);
            /* outside: the hull's flesh, ribbed tubes and wrinkles */
            const float t = std::sin(u * 0.20f + 7.0f * fbm(u * 0.006f, v * 0.003f, 3, seed + 77));
            const float hull = 0.22f * (0.5f + 0.5f * t) * (0.5f + 0.5f * t) + 0.05f * ridge + 0.01f * fine;
            H[i] = 1.0f * bodyB[i] + 0.55f * raisedB[i] - 0.65f * recessB[i] + body[i] * det + (1.0f - body[i]) * hull + slime[i];
        }
    });
    auto Hb = H;
    blurF(Hb, w, h, std::max(2, (int)(7.0f * sc)));

    juce::Image::BitmapData bd(albedo, juce::Image::BitmapData::readWrite);
    const float G = 5.0f * sc;
    parallelRows(h, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)(y * w + x);
            const float hx = H[(size_t)(y * w + std::min(x + 1, w - 1))] - H[(size_t)(y * w + std::max(x - 1, 0))];
            const float hy = H[(size_t)(std::min(y + 1, h - 1) * w + x)] - H[(size_t)(std::max(y - 1, 0) * w + x)];
            float nx = -hx * G * 0.5f, ny = -hy * G * 0.5f, nz = 1.0f;
            norm3(nx, ny, nz);
            const float ao = std::clamp(1.0f - 1.6f * std::max(0.0f, Hb[i] - H[i]), 0.4f, 1.0f);
            const float sl = std::min(1.0f, slime[i] * 4.0f);
            const float u = (float)x / sc, v = (float)y / sc;
            const float crust = smooth(0.55f, 0.72f, fbm(u * 0.05f, v * 0.05f, 3, seed + 113));
            const float mt = std::min(1.0f, melt[i]) * (1.0f - 0.7f * crust);   /* (a crust on the melt: dull) */
            /* grime: what gathers in the crevices and never gets wiped (olive, oily) */
            const float grime = std::clamp((Hb[i] - H[i]) * 5.0f, 0.0f, 1.0f) * (0.5f + 0.5f * fbm(u * 0.08f, v * 0.08f, 2, seed + 131));
            const float gloss = 40.0f + 50.0f * body[i] + 160.0f * sl + 220.0f * mt;
            const float spec = 0.35f + 0.6f * body[i] + 1.1f * sl + 1.6f * mt;
            auto *px = bd.getPixelPointer(x, y);   /* (RGB: b, g, r in memory on every platform JUCE runs) */
            const juce::Colour c = bd.getPixelColour(x, y);
            float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
            /* molten: an oily liquid mirror (greenish, the room's cyan in it); grime over all */
            r += (0.36f - r) * 0.7f * mt, g += (0.45f - g) * 0.7f * mt, b += (0.43f - b) * 0.7f * mt;
            r += (0.05f - r) * 0.6f * grime, g += (0.06f - g) * 0.6f * grime, b += (0.03f - b) * 0.6f * grime;
            /* the wear of centuries: edges rubbed bright where hands went, patina in blotches */
            const float wear = std::clamp((std::fabs(hx) + std::fabs(hy)) * G * 0.9f - 0.25f, 0.0f, 1.0f) * body[i] * (1.0f - mt);
            r += (0.52f - r) * 0.45f * wear, g += (0.50f - g) * 0.45f * wear, b += (0.42f - b) * 0.45f * wear;
            const float pat = smooth(0.58f, 0.75f, fbm(u * 0.03f + 7.0f, v * 0.03f, 3, seed + 151)) * body[i] * (1.0f - mt);
            r *= 1.0f - 0.35f * pat, g *= 1.0f - 0.25f * pat, b *= 1.0f - 0.4f * pat;
            lightPixel(r, g, b, nx, ny, nz, (float)x / sc, (float)y / sc, gloss, spec, sl, ao, 0.35f + 0.4f * body[i] + 0.8f * mt);
            juce::ignoreUnused(px);
            {   /* the metal is wet black chrome: it mirrors the room, darker in the crevices, dulled where the grime sits */
                float cr, cg, cb;
                chromeEnv(nx, ny, nz, cr, cg, cb);
                const float k = std::clamp(body[i] * (0.95f - 0.35f * grime) * (1.0f - 0.5f * sl) * (1.0f - 0.92f * recess[i] * (1.0f - raised[i])) * (1.0f - keep[i]), 0.0f, 1.0f),
                            a = 0.2f + 0.8f * ao;
                r += (cr * a - r) * k, g += (cg * a - g) * k, b += (cb * a - b) * k;
            }
            {   /* lit from inside: laser green in the metal round the glass and along the veins, deep in the crevices most */
                const float e = inner[i] * (0.6f + 0.6f * (1.0f - ao)) * (1.0f - 0.9f * keep[i]);
                r += 0.10f * e, g += 0.48f * e, b += 0.02f * e;
            }
            bd.setPixelColour(x, y, juce::Colour(to8(r), to8(g), to8(b)));
        }
    });
}

/* ------------------------------------------------------------------ knobs --- */
float knobMargin(float r) { return r * 0.3f + 6.0f; }

juce::Image knob(float r, int style, uint32_t seed, float sc)
{
    const float m = knobMargin(r), R = (r + m) * sc;
    const int n = std::max(8, (int)std::ceil(R * 2.0f));
    const float c = (float)n * 0.5f, rp = r * sc, ph = (float)(seed & 1023u) * 0.01f;
    /* its own form: lobes, an egg's stretch, growths on it; its own stuff */
    uint32_t s = seed * 747796405u + 3u;
    auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
    const int lobes = 2 + (int)(rnd() * 4.0f);
    const float lobeA = 0.03f + 0.10f * rnd(), elong = 0.12f * rnd(), ph2 = rnd() * 6.283f;
    const int stuff = (int)(rnd() * 4.0f);      /* 0 bone, 1 dark chitin, 2 jelly, 3 corroded metal */
    struct Bump { float x, y, r, h; };
    std::vector<Bump> bumps;
    for (int k = 0, nb = (int)(rnd() * 5.0f); k < nb; ++k) {
        const float a = rnd() * 6.283f, d0 = 0.35f + 0.5f * rnd();
        bumps.push_back({std::cos(a) * d0 * rp, std::sin(a) * d0 * rp, rp * (0.10f + 0.16f * rnd()), rp * (0.06f + 0.10f * rnd())});
    }
    /* the height (in pixels) and what it is made of, first; the light from the height's slopes */
    std::vector<float> H((size_t)(n * n), 0.0f), A((size_t)(n * n), 0.0f), V((size_t)(n * n), 0.0f), I((size_t)(n * n), 0.0f);
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) {
            const float dx = (float)x + 0.5f - c, dy = (float)y + 0.5f - c, th = std::atan2(dy, dx);
            const float rr = rp * (1.0f + 0.07f * (vnoise(th * 1.6f + ph, ph, seed) - 0.5f) * 2.0f + lobeA * std::cos((float)lobes * th + ph)
                                   + elong * std::cos(2.0f * th + ph2) - lobeA * 0.5f - elong * 0.3f);
            const float d = std::sqrt(dx * dx + dy * dy), q = d / rr;
            const size_t i = (size_t)(y * n + x);
            A[i] = std::clamp((rr - d) / (1.6f * sc) + 0.5f, 0.0f, 1.0f);   /* (a soft edge, not a cut one) */
            if (q >= 1.0f)
                continue;
            const float u = dx / rp * 30.0f, v = dy / rp * 30.0f;
            float ridge = 1.0f - std::fabs(2.0f * fbm(u * 0.07f + 3.0f * fbm(u * 0.03f, v * 0.03f, 2, seed + 7), v * 0.07f, 3, seed + 3) - 1.0f);
            ridge = std::pow(ridge, 6.0f);
            /* a chrome bezel (a fat wet torus) round a glass dome; in the glass a star of fibres (an eye's iris for style 1) */
            const float qb = 0.74f, ring = (q - 0.87f) / 0.13f;
            float h = q > qb ? rp * 0.20f * std::sqrt(std::max(0.0f, 1.0f - ring * ring)) + rp * 0.06f : 0.0f;
            h *= smooth(1.0f, 0.90f, q) * 0.4f + 0.6f;
            if (q <= qb + 0.03f)
                h = std::max(h, rp * 0.30f * std::sqrt(std::max(0.0f, 1.0f - (q / qb) * (q / qb))) + rp * 0.04f);
            const float star = std::pow(std::fabs(std::cos(th * (float)(lobes + 3) * 0.5f + 0.9f * fbm(q * 3.0f, th, 2, seed))), 6.0f)
                               * smooth(0.05f, 0.25f, q) * smooth(qb, qb - 0.1f, q);
            if (style == 0) {
                V[i] = std::clamp(star + 0.4f * ridge * (q < qb ? 1.0f : 0.0f), 0.0f, 1.0f);
                h += rp * 0.03f * star;
            } else {
                const float iris = smooth(0.44f, 0.26f, q);
                h -= rp * 0.10f * iris;
                V[i] = star * (1.0f - iris) + 0.6f * ridge * iris;
                I[i] = iris;
            }
            I[i] = std::max(I[i], 0.0f);
            A[i] = A[i];
            for (const auto &bp : bumps) {      /* growths */
                const float bd = ((dx - bp.x) * (dx - bp.x) + (dy - bp.y) * (dy - bp.y)) / (bp.r * bp.r);
                if (bd < 1.0f)
                    h += bp.h * std::pow(1.0f - bd, 1.5f);
            }
            H[i] = h;
        }
    });
    juce::Image img = swtd::picture(juce::Image::ARGB, n, n, true);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) {
            const size_t i = (size_t)(y * n + x);
            const float dx = (float)x + 0.5f - c, dy = (float)y + 0.5f - c;
            /* its shadow on the panel, below and right */
            const float sd = std::sqrt((dx - rp * 0.08f) * (dx - rp * 0.08f) + (dy - rp * 0.24f) * (dy - rp * 0.24f)) / (rp * 1.15f);
            float sa = std::clamp(1.0f - sd, 0.0f, 1.0f);
            sa = 0.8f * sa * sa;
            if (A[i] <= 0.0f) {
                bd.setPixelColour(x, y, juce::Colours::black.withAlpha(sa));
                continue;
            }
            auto at = [&](int xx, int yy) { return H[(size_t)(std::clamp(yy, 0, n - 1) * n + std::clamp(xx, 0, n - 1))]; };
            float nx = -(at(x + 1, y) - at(x - 1, y)) * 0.5f, ny = -(at(x, y + 1) - at(x, y - 1)) * 0.5f, nz = 1.0f;
            {   /* (the slope at the rim held, so the edge turns away gently instead of flashing) */
                const float gl = std::sqrt(nx * nx + ny * ny), cap = 1.4f;
                if (gl > cap)
                    nx *= cap / gl, ny *= cap / gl;
            }
            norm3(nx, ny, nz);
            float ar, ag, ab, emis = 0.0f;
            const float qk = std::sqrt(dx * dx + dy * dy) / rp, bez = smooth(0.70f, 0.78f, qk);
            {   /* the glass: deep emerald, its fibres silver-green, a ring of acid light just inside the bezel */
                const float v = V[i], tint = (float)(stuff) * 0.03f;
                ar = 0.015f + 0.30f * v, ag = 0.07f + tint + 0.42f * v, ab = 0.05f + 0.30f * v;
                emis = 0.10f + 0.55f * std::exp(-std::pow((qk - 0.66f) / 0.07f, 2.0f)) + (style == 1 ? 0.5f * I[i] * (0.4f + v) : 0.15f * v);
            }
            const float ao = 0.6f + 0.4f * std::clamp(H[i] / (rp * 0.55f), 0.0f, 1.0f);
            /* (the lamp and the key as on the panel, at the knob's own place: its highlight where a wet dome has it) */
            lightPixel(ar, ag, ab, nx, ny, nz, 900.0f, 300.0f, 220.0f, 2.4f, 0.0f, ao, 1.0f);
            ar += emis * 0.22f, ag += emis * 0.85f, ab += emis * 0.08f;
            {   /* the bezel: liquid chrome */
                float cr, cg, cb;
                chromeEnv(nx, ny, nz, cr, cg, cb);
                const float a = 0.25f + 0.75f * ao;
                ar += (cr * a - ar) * bez, ag += (cg * a - ag) * bez, ab += (cb * a - ab) * bez;
            }
            {   /* the underside of the rim, turning away into its own shadow */
                const float q2 = std::sqrt(dx * dx + dy * dy) / rp, k = 0.62f + 0.38f * smooth(1.04f, 0.86f, q2);
                ar *= k, ag *= k, ab *= k;
            }
            const juce::Colour pc(to8(ar), to8(ag), to8(ab));
            bd.setPixelColour(x, y, juce::Colours::black.withAlpha(sa).interpolatedWith(pc, A[i]));
        }
    });
    return img;
}

/* a membrane: round (w == h) or a capsule; light from under it shows through its middle */
juce::Image pod(float wu, float hu, uint32_t seed, float sc, juce::Colour tint)
{
    const float m = 6.0f;
    const int W = std::max(8, (int)std::ceil((wu + 2 * m) * sc)), Hh = std::max(8, (int)std::ceil((hu + 2 * m) * sc));
    juce::Image img = swtd::picture(juce::Image::ARGB, W, Hh, true);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    const float cx = (float)W * 0.5f, cy = (float)Hh * 0.5f, rad = hu * 0.5f * sc, half = std::max(0.0f, (wu - hu) * 0.5f * sc);
    /* its own form: lobes, a lean, a lump; its own veins */
    uint32_t s = seed * 2891336453u + 11u;
    auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
    const int lobes = 2 + (int)(rnd() * 4.0f);
    const float lobeA = 0.04f + 0.09f * rnd(), lph = rnd() * 6.283f, lean = (rnd() - 0.5f) * 0.25f, veinF = 0.15f + 0.2f * rnd();
    const float lx = (rnd() - 0.5f) * wu * 0.6f * sc, ly = (rnd() - 0.5f) * hu * 0.5f * sc, lr = hu * (0.15f + 0.15f * rnd()) * sc;
    parallelRows(Hh, [&](int y) {
        for (int x = 0; x < W; ++x) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            dy -= lean * dx;                     /* (it leans) */
            const float th = std::atan2(dy, dx);
            const float ax = std::max(0.0f, std::fabs(dx) - half);
            const float u = (float)x / sc, v = (float)y / sc;
            const float wob = 1.0f + 0.07f * (fbm(u * 0.15f, v * 0.15f, 2, seed) - 0.5f) * 2.0f + lobeA * std::cos((float)lobes * th + lph)
                              + 0.35f * std::exp(-((dx - lx) * (dx - lx) + (dy - ly) * (dy - ly)) / (lr * lr));   /* (a lump) */
            const float d = std::sqrt(ax * ax + dy * dy) / (rad * wob);
            const float sd = std::sqrt(ax * ax + (dy - rad * 0.2f) * (dy - rad * 0.2f)) / (rad * 1.15f);
            float sa = std::clamp(1.0f - sd, 0.0f, 1.0f);
            sa = 0.7f * sa * sa;
            if (d >= 1.0f + 1.5f / rad) {
                bd.setPixelColour(x, y, juce::Colours::black.withAlpha(sa));
                continue;
            }
            const float cov = std::clamp((1.0f - d) * rad / (1.6f * sc) + 0.5f, 0.0f, 1.0f), q = std::min(d, 1.0f);
            float vein = 1.0f - std::fabs(2.0f * fbm(u * veinF + 2.0f * fbm(u * 0.05f, v * 0.05f, 2, seed + 5), v * veinF, 3, seed + 9) - 1.0f);
            vein = std::pow(vein, 7.0f);
            /* the dome's slope */
            const float s = std::min(1.3f, q / std::sqrt(std::max(0.02f, 1.0f - q * q)));   /* (a rounded rim, not a cut one) */
            const float l = std::max(1e-3f, std::sqrt(ax * ax + dy * dy));
            float nx = (ax / l) * (dx < 0 ? -1.0f : 1.0f) * s * 0.8f, ny = (dy / l) * s * 0.8f, nz = 1.0f;
            nx += vein * 0.12f;
            norm3(nx, ny, nz);
            float r = tint.getFloatRed() * 0.28f + 0.02f, g = tint.getFloatGreen() * 0.28f + 0.03f, b = tint.getFloatBlue() * 0.28f + 0.03f;
            r *= 1.0f - 0.6f * vein, g *= 1.0f - 0.6f * vein, b *= 1.0f - 0.6f * vein;
            lightPixel(r, g, b, nx, ny, nz, 0.0f, 0.0f, 150.0f, 1.5f, 0.0f, 1.0f, 0.7f);
            {
                const float k = 0.6f + 0.4f * smooth(1.0f, 0.84f, q);   /* (the rim turns under, into shadow) */
                r *= k, g *= k, b *= k;
            }
            /* the middle lets the light under it through: less opaque there, the veins and the rim opaque */
            const float a = std::clamp(0.42f + 0.55f * q * q + 0.5f * vein, 0.0f, 1.0f);
            const juce::Colour pc = juce::Colour(to8(r), to8(g), to8(b)).withAlpha(a);
            bd.setPixelColour(x, y, juce::Colours::black.withAlpha(sa * (1.0f - cov)).interpolatedWith(pc, cov));
        }
    });
    return img;
}

/* -------------------------------------------------------------------- glow --- */
void blur(juce::Image &img, int r, int passes)
{
    if (r < 1 || img.isNull())
        return;
    const int w = img.getWidth(), h = img.getHeight();
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::readWrite);
    std::vector<float> ch[4];
    for (auto &c : ch)
        c.assign((size_t)(w * h), 0.0f);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto *p = bd.getPixelPointer(x, y);
            for (int k = 0; k < 4; ++k)
                ch[k][(size_t)(y * w + x)] = (float)p[k];
        }
    for (int k = 0; k < 4; ++k)
        for (int p = 0; p < passes; ++p) {
            std::vector<float> &f = ch[k];
            std::vector<float> tmp((size_t)(w * h));
            for (int y = 0; y < h; ++y) {
                float acc = 0.0f;
                for (int x = -r; x <= r; ++x)
                    acc += f[(size_t)(y * w + std::clamp(x, 0, w - 1))];
                for (int x = 0; x < w; ++x) {
                    tmp[(size_t)(y * w + x)] = acc / (float)(2 * r + 1);
                    acc += f[(size_t)(y * w + std::min(x + r + 1, w - 1))] - f[(size_t)(y * w + std::max(x - r, 0))];
                }
            }
            for (int x = 0; x < w; ++x) {
                float acc = 0.0f;
                for (int y = -r; y <= r; ++y)
                    acc += tmp[(size_t)(std::clamp(y, 0, h - 1) * w + x)];
                for (int y = 0; y < h; ++y) {
                    f[(size_t)(y * w + x)] = acc / (float)(2 * r + 1);
                    acc += tmp[(size_t)(std::min(y + r + 1, h - 1) * w + x)] - tmp[(size_t)(std::max(y - r, 0) * w + x)];
                }
            }
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            auto *p = bd.getPixelPointer(x, y);
            for (int k = 0; k < 4; ++k)
                p[k] = (juce::uint8)std::clamp((int)(ch[k][(size_t)(y * w + x)] + 0.5f), 0, 255);
        }
}
} // namespace organic
} // namespace cui
