/* The panel as the approved picture (tools/skin/reference.png): the picture, cleaned of every live text and state
 * (tools/skin/make_skin.py), with the live parts drawn on top where the picture has them. Coordinates here are the
 * picture's pixels (1584 x 993); SP() turns them into panel units (1440 x 900). */

namespace skinpos {
constexpr float KX = 1440.0f / 1584.0f, KY = 900.0f / 993.0f;
inline juce::Point<float> SP(float x, float y) { return {x * KX, y * KY}; }
inline juce::Rectangle<float> SR(float cx, float cy, float w, float h) { return {(cx - w * 0.5f) * KX, (cy - h * 0.5f) * KY, w * KX, h * KY}; }
const float TABX[9] = {867, 945, 1021, 1098, 1171, 1246, 1326, 1399, 1467};
const float INSTX[8] = {127, 256, 386, 518, 648, 780, 912, 1041};
const float STEPX[16] = {122, 187, 255, 323, 393, 460, 530, 598, 667, 735, 805, 872, 940, 1010, 1080, 1148};
const float PAGEX[4] = {1223, 1303, 1382, 1461};
const float KNOBX[4] = {892, 1044, 1197, 1348};
const juce::Colour GREEN{0xffa6ff3c}, GREEN_D{0xff031204};

juce::Image load(const char *data, int size) { return juce::ImageFileFormat::loadFrom(data, (size_t)size); }
}
using namespace skinpos;

Panel::Skin::Skin()
{
    bg = load(BinaryData::bg_jpg, BinaryData::bg_jpgSize);
    const char *kd[9] = {BinaryData::k0_png, BinaryData::k1_png, BinaryData::k2_png, BinaryData::k3_png, BinaryData::mass_png,
                         BinaryData::chaos_png, BinaryData::level_png, BinaryData::length_png, BinaryData::link_png};
    const int ks[9] = {BinaryData::k0_pngSize, BinaryData::k1_pngSize, BinaryData::k2_pngSize, BinaryData::k3_pngSize,
                       BinaryData::mass_pngSize, BinaryData::chaos_pngSize, BinaryData::level_pngSize, BinaryData::length_pngSize,
                       BinaryData::link_pngSize};
    for (int i = 0; i < 9; ++i)
        knob[i] = load(kd[i], ks[i]);
    stepOn[0] = load(BinaryData::step_on0_png, BinaryData::step_on0_pngSize);
    stepOn[1] = load(BinaryData::step_on1_png, BinaryData::step_on1_pngSize);
    stepOn[2] = load(BinaryData::step_on2_png, BinaryData::step_on2_pngSize);
    pageOn = load(BinaryData::page_on_png, BinaryData::page_on_pngSize);
    tabOn = load(BinaryData::tab_on_png, BinaryData::tab_on_pngSize);
    ring = load(BinaryData::kick_ring_png, BinaryData::kick_ring_pngSize);
    const char *names[9] = {"k0", "k1", "k2", "k3", "mass", "chaos", "level", "length", "link"};
    auto res = [](const juce::String &n) {
        int sz = 0;
        const char *d = BinaryData::getNamedResource(n.replaceCharacter('.', '_').toRawUTF8(), sz);
        return d ? load(d, sz) : juce::Image();
    };
    for (int i = 0; i < 9; ++i) {
        Turn &t = turn[i];
        const juce::String b = juce::String("t_") + names[i];
        const juce::Image base = res(b + "_base.png").convertedToFormat(juce::Image::ARGB);
        const juce::Image li = res(b + "_light.png");
        t.spec = res(b + "_spec.png").convertedToFormat(juce::Image::ARGB);
        t.n = base.getWidth();
        t.rgba.resize((size_t)(t.n * t.n * 4));
        t.light.resize((size_t)(t.n * t.n));
        for (int y = 0; y < t.n; ++y)
            for (int x = 0; x < t.n; ++x) {
                const auto c = base.getPixelAt(x, y);
                const size_t i4 = (size_t)(y * t.n + x) * 4;
                const float a = c.getFloatAlpha();
                t.rgba[i4] = c.getFloatRed() * a, t.rgba[i4 + 1] = c.getFloatGreen() * a, t.rgba[i4 + 2] = c.getFloatBlue() * a;
                t.rgba[i4 + 3] = a;
                t.light[(size_t)(y * t.n + x)] = juce::jmax(0.03f, li.getPixelAt(x, y).getFloatRed());
            }
        t.out = juce::Image(juce::Image::ARGB, t.n, t.n, true);
    }
    {
        const juce::Image l = load(BinaryData::lens_jpg, BinaryData::lens_jpgSize);
        lensN = l.getWidth();
        lens.resize((size_t)(lensN * lensN * 3));
        for (int y = 0; y < lensN; ++y)
            for (int x = 0; x < lensN; ++x) {
                const auto c = l.getPixelAt(x, y);
                const size_t i3 = (size_t)(y * lensN + x) * 3;
                lens[i3] = c.getFloatRed(), lens[i3 + 1] = c.getFloatGreen(), lens[i3 + 2] = c.getFloatBlue();
            }
        lensOut = juce::Image(juce::Image::ARGB, 320, 320, true);
    }
    {
        const juce::Image a = load(BinaryData::acid_png, BinaryData::acid_pngSize);
        acidW = a.getWidth(), acidH = a.getHeight();
        acidMask.resize((size_t)(acidW * acidH));
        acidPhase.resize((size_t)(acidW * acidH));
        for (int y = 0; y < acidH; ++y)
            for (int x = 0; x < acidW; ++x) {
                const auto c = a.getPixelAt(x, y);
                acidMask[(size_t)(y * acidW + x)] = c.getRed();
                acidPhase[(size_t)(y * acidW + x)] = c.getGreen();
            }
        acidOut = juce::Image(juce::Image::ARGB, acidW, acidH, true);
    }
    {   /* the clean picture at 1x, from the 2x one */
        src.resize((size_t)(1584 * 993 * 3));
        const juce::Image b = bg.convertedToFormat(juce::Image::RGB);
        juce::Image::BitmapData bd(b, juce::Image::BitmapData::readOnly);
        const int bw = b.getWidth(), bh = b.getHeight();
        for (int y = 0; y < 993; ++y)
            for (int x = 0; x < 1584; ++x) {
                float c[3] = {0, 0, 0};
                for (int k = 0; k < 4; ++k) {
                    const auto p = bd.getPixelColour(juce::jmin(bw - 1, 2 * x + (k & 1)), juce::jmin(bh - 1, 2 * y + (k >> 1)));
                    c[0] += p.getFloatRed(), c[1] += p.getFloatGreen(), c[2] += p.getFloatBlue();
                }
                for (int ch = 0; ch < 3; ++ch)
                    src[(size_t)(y * 1584 + x) * 3 + (size_t)ch] = (unsigned char)juce::jlimit(0, 255, (int)(c[ch] * 63.75f));
            }
    }
    {
        int sz = 0;
        const char *d = BinaryData::getNamedResource("flow_txt", sz);
        juce::StringArray lines;
        lines.addLines(juce::String::fromUTF8(d, sz));
        for (int i = 0; i < lines.size(); ++i) {
            auto t = juce::StringArray::fromTokens(lines[i], " ", "");
            if (t.size() < 6)
                continue;
            Flow f{t[0].getIntValue(), t[1].getIntValue(), t[2].getIntValue(), t[3].getIntValue(), t[4].getFloatValue(), t[5].getFloatValue(), {}, {}};
            int msz = 0;
            const char *md = BinaryData::getNamedResource(("flow" + juce::String(i) + "_png").toRawUTF8(), msz);
            const juce::Image mi = md ? load(md, msz) : juce::Image();
            const int w = f.x1 - f.x0, h = f.y1 - f.y0;
            f.m.assign((size_t)(w * h), 0.0f);
            if (mi.isValid())
                for (int y = 0; y < h && y < mi.getHeight(); ++y)
                    for (int x = 0; x < w && x < mi.getWidth(); ++x)
                        f.m[(size_t)(y * w + x)] = mi.getPixelAt(x, y).getFloatRed();
            const float l = std::sqrt(f.dx * f.dx + f.dy * f.dy);
            f.dx /= juce::jmax(0.01f, l), f.dy /= juce::jmax(0.01f, l);
            f.out = juce::Image(juce::Image::ARGB, w, h, true);
            flows.push_back(std::move(f));
        }
        d = BinaryData::getNamedResource("tips_txt", sz);
        lines.clear();
        lines.addLines(juce::String::fromUTF8(d, sz));
        for (auto &l : lines) {
            auto t = juce::StringArray::fromTokens(l, " ", "");
            if (t.size() >= 2)
                tips.push_back({t[0].getFloatValue(), t[1].getFloatValue()});
        }
    }
    brain = load(BinaryData::brain_png, BinaryData::brain_pngSize);
    caustic = juce::Image(juce::Image::ARGB, 128, 128, true);
}

/* the marked places: the acid's own surface moves along (two layers, crossfaded, so it never jumps back),
 * and it pulses with the heart */
void Panel::paintFlow(juce::Graphics &g, Skin &sk)
{
    const float per = 1.15f, tau = std::fmod(tsec, per);
    auto bump = [](float x, float w) { return std::exp(-(x * x) / (w * w)); };
    const float heart = bump(tau - 0.05f, 0.07f) + 0.55f * bump(tau - 0.30f, 0.08f) + 0.3f * energySm;
    const unsigned char *S = sk.src.data();
    auto sample = [S](float x, float y, float *c) {
        x = juce::jlimit(0.0f, 1582.0f, x), y = juce::jlimit(0.0f, 991.0f, y);
        const int ix = (int)x, iy = (int)y;
        const float ax = x - (float)ix, ay = y - (float)iy;
        const unsigned char *p = S + (size_t)(iy * 1584 + ix) * 3;
        for (int ch = 0; ch < 3; ++ch)
            c[ch] = ((float)p[ch] * (1 - ax) + (float)p[3 + ch] * ax) * (1 - ay)
                    + ((float)p[1584 * 3 + ch] * (1 - ax) + (float)p[1584 * 3 + 3 + ch] * ax) * ay;
    };
    int fi = 0;
    for (auto &f : sk.flows) {
        const int w = f.x1 - f.x0, h = f.y1 - f.y0;
        if (((fi++ + frameNo) & 1) == 0) {       /* (half the places per frame, in turn) */
            g.setOpacity(1.0f);
            g.drawImage(f.out, R((float)f.x0 * KX, (float)f.y0 * KY, (float)w * KX, (float)h * KY), juce::RectanglePlacement::stretchToFit);
            continue;
        }
        const float speed = f.dy < -0.5f ? 0.12f : 0.28f, L = f.dy < -0.5f ? 10.0f : 18.0f;
        juce::Image::BitmapData bd(f.out, juce::Image::BitmapData::writeOnly);
        organic::parallelRows(h, [&](int y) {
            auto *row = bd.getLinePointer(y);
            for (int x = 0; x < w; ++x) {
                auto *px = (juce::PixelARGB *)(row + x * bd.pixelStride);
                const float m = f.m[(size_t)(y * w + x)];
                if (m < 0.02f) {
                    px->setARGB(0, 0, 0, 0);
                    continue;
                }
                const float X = (float)(f.x0 + x), Y = (float)(f.y0 + y);
                const float off = 0.18f * std::sin(X * 0.043f) + 0.18f * std::cos(Y * 0.061f);   /* (not all in step) */
                float f1 = tsec * speed + off;
                f1 -= std::floor(f1);
                float f2 = f1 + 0.5f;
                f2 -= std::floor(f2);
                float a[3], b[3];
                sample(X - f.dx * L * f1, Y - f.dy * L * f1, a);
                sample(X - f.dx * L * f2, Y - f.dy * L * f2, b);
                const float wb = std::abs(1.0f - 2.0f * f1);
                const float wave = 0.5f + 0.5f * std::sin((X * f.dx + Y * f.dy) * 0.035f - tsec * 2.2f);
                const float glow = m * (0.10f + 0.32f * heart * (0.5f + 0.5f * wave) + 0.10f * wave);
                const float r = (a[0] * (1 - wb) + b[0] * wb) / 255.0f + glow * 0.55f;
                const float gg = (a[1] * (1 - wb) + b[1] * wb) / 255.0f + glow * 0.95f;
                const float bl = (a[2] * (1 - wb) + b[2] * wb) / 255.0f + glow * 0.15f;
                px->setARGB((juce::uint8)(m * 255.0f), (juce::uint8)(juce::jmin(1.0f, r) * m * 255.0f),
                            (juce::uint8)(juce::jmin(1.0f, gg) * m * 255.0f), (juce::uint8)(juce::jmin(1.0f, bl) * m * 255.0f));
            }
        });
        g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
        g.drawImage(f.out, R((float)f.x0 * KX, (float)f.y0 * KY, (float)w * KX, (float)h * KY), juce::RectanglePlacement::stretchToFit);
    }
}

/* drops: they swell at the drips' tips, let go, fall, and the next one grows */
void Panel::paintDrops(juce::Graphics &g, Skin &sk)
{
    for (size_t i = 0; i < sk.tips.size(); ++i) {
        const auto tp = sk.tips[i];
        const float period = 3.5f + (float)((i * 37) % 23) * 0.25f, ph0 = (float)((i * 53) % 100) / 100.0f;
        float ph = tsec / period + ph0;
        ph -= std::floor(ph);
        const unsigned char *c = sk.src.data() + (size_t)(juce::jlimit(0, 992, (int)tp.y - 3) * 1584 + (int)tp.x) * 3;
        const juce::Colour body((juce::uint8)c[0], (juce::uint8)c[1], (juce::uint8)c[2]);
        const juce::Colour lit = body.brighter(0.9f), deep = body.darker(0.8f);
        auto drop = [&](float x, float y, float r, float stretch, float alpha) {
            juce::ColourGradient gr(deep.withAlpha(alpha), x - r, y, deep.withAlpha(alpha), x + r, y, false);
            gr.addColour(0.38, lit.withAlpha(alpha));
            gr.addColour(0.62, body.withAlpha(alpha));
            g.setGradientFill(gr);
            juce::Path p;
            p.startNewSubPath(x, y - r * stretch * 1.4f);
            p.cubicTo(x + r * 0.35f, y - r * stretch * 0.7f, x + r, y - r * 0.3f, x + r, y + r * 0.15f);
            p.cubicTo(x + r, y + r * 1.05f, x - r, y + r * 1.05f, x - r, y + r * 0.15f);
            p.cubicTo(x - r, y - r * 0.3f, x - r * 0.35f, y - r * stretch * 0.7f, x, y - r * stretch * 1.4f);
            g.fillPath(p);
            g.setColour(juce::Colour(0xfff0ffe0).withAlpha(0.6f * alpha));
            g.fillEllipse(x - r * 0.45f, y - r * 0.15f, r * 0.4f, r * 0.5f);
        };
        const auto at = SP(tp.x, tp.y);
        const float rmax = 3.2f * KX;
        if (ph < 0.78f) {                        /* swelling at the tip */
            const float gph = ph / 0.78f, r = rmax * (0.35f + 0.65f * gph * gph);
            drop(at.x, at.y + r * 0.6f * gph, r, 1.0f + 0.6f * gph, 0.9f);
        } else {                                 /* falling */
            const float tf = (ph - 0.78f) * period, y = at.y + rmax + 0.5f * 520.0f * tf * tf;
            if (y < H + 10.0f)
                drop(at.x, y, rmax * 0.9f, 1.3f + juce::jmin(0.6f, tf * 1.2f), juce::jlimit(0.0f, 0.9f, (H + 10.0f - y) / 30.0f));
        }
    }
}

/* the green that keeps the machine alive: a heartbeat (lub-dub) and a pulse that runs through it like blood */
void Panel::paintAcid(juce::Graphics &g, Skin &sk)
{
    const float per = 1.15f, tau = std::fmod(tsec, per);
    auto bump = [](float x, float w) { return std::exp(-(x * x) / (w * w)); };
    const float heart = bump(tau - 0.05f, 0.07f) + 0.55f * bump(tau - 0.30f, 0.08f) + 0.25f * energySm;
    float lut[256];
    for (int i = 0; i < 256; ++i) {              /* the travelling pulse, by phase */
        const float w = 0.5f + 0.5f * std::sin((float)i / 256.0f * 6.2832f * 3.0f - tsec * 2.4f);
        lut[i] = juce::jlimit(0.0f, 1.0f, 0.02f + 0.07f * w * w + 0.10f * heart * (0.4f + 0.6f * w));   /* (faint: the marked places carry the pulse) */
    }
    if ((frameNo & 1) == 1) {                    /* (every second frame, the other one than the lens) */
        juce::Image::BitmapData bd(sk.acidOut, juce::Image::BitmapData::writeOnly);
        organic::parallelRows(sk.acidH, [&](int y) {
            auto *row = bd.getLinePointer(y);
            for (int x = 0; x < sk.acidW; ++x) {
                const size_t i = (size_t)(y * sk.acidW + x);
                const float a = (float)sk.acidMask[i] / 255.0f * lut[sk.acidPhase[i]];
                auto *px = (juce::PixelARGB *)(row + x * bd.pixelStride);
                px->setARGB((juce::uint8)(a * 255.0f), (juce::uint8)(a * 0.72f * 255.0f), (juce::uint8)(a * 255.0f), (juce::uint8)(a * 0.25f * 255.0f));
            }
        });
    }
    g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
    g.drawImage(sk.acidOut, R(0, 0, W, H), juce::RectanglePlacement::stretchToFit);
}

/* the lens: a liquid, never still; the brain floats in it */
void Panel::paintLensLiquid(juce::Graphics &g, Skin &sk)
{
    const bool fresh = (frameNo & 1) == 0;       /* (the slow liquid is recomputed every second frame) */
    const int N = sk.lensOut.getWidth(), S = sk.lensN;
    const float t = tsec, k = (float)S / (float)N;
    if (fresh) {
    juce::Image::BitmapData bd(sk.lensOut, juce::Image::BitmapData::writeOnly);
    organic::parallelRows(N, [&](int y) {
        auto *row = bd.getLinePointer(y);
        for (int x = 0; x < N; ++x) {
            const float u = ((float)x + 0.5f) / (float)N * 2.0f - 1.0f, v = ((float)y + 0.5f) / (float)N * 2.0f - 1.0f;
            const float d = std::sqrt(u * u + v * v);
            auto *px = (juce::PixelARGB *)(row + x * bd.pixelStride);
            if (d > 0.985f) {
                px->setARGB(0, 0, 0, 0);
                continue;
            }
            const float inside = juce::jlimit(0.0f, 1.0f, (0.95f - d) / 0.08f);
            float sx = ((float)x + 0.5f) * k, sy = ((float)y + 0.5f) * k;
            /* the liquid: slow refraction waves */
            const float rim = inside * (0.35f + 0.65f * juce::jlimit(0.0f, 1.0f, (d - 0.55f) / 0.35f));   /* (most at the glass's edge) */
            sx += rim * (1.6f * std::sin(v * 7.0f + t * 0.6f) + 0.7f * std::sin((u + v) * 11.0f - t * 0.45f));
            sy += rim * (1.6f * std::cos(u * 6.0f - t * 0.5f) + 0.7f * std::cos((u - v) * 10.0f + t * 0.4f));
            sx = juce::jlimit(0.0f, (float)S - 1.001f, sx - 0.5f), sy = juce::jlimit(0.0f, (float)S - 1.001f, sy - 0.5f);
            const int ix = (int)sx, iy = (int)sy;
            const float ax = sx - (float)ix, ay = sy - (float)iy;
            float c[3];
            for (int ch = 0; ch < 3; ++ch) {
                auto at = [&](int xx, int yy) { return sk.lens[(size_t)(yy * S + xx) * 3 + (size_t)ch]; };
                c[ch] = (at(ix, iy) * (1 - ax) + at(ix + 1, iy) * ax) * (1 - ay) + (at(ix, iy + 1) * (1 - ax) + at(ix + 1, iy + 1) * ax) * ay;
            }
            const float al = juce::jlimit(0.0f, 1.0f, (0.985f - d) / 0.03f);
            px->setARGB((juce::uint8)(al * 255.0f), (juce::uint8)(c[0] * al * 255.0f), (juce::uint8)(c[1] * al * 255.0f),
                        (juce::uint8)(c[2] * al * 255.0f));
        }
    });
    }
    const auto c = SP(397, 345);
    const float rw = 204.0f * KX, rh = 204.0f * KY;
    g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
    g.drawImage(sk.lensOut, R(c.x - rw, c.y - rh, 2 * rw, 2 * rh), juce::RectanglePlacement::stretchToFit);
    juce::Graphics::ScopedSaveState ss(g);
    {
        juce::Path glass;
        glass.addEllipse(c.x - rw * 0.97f, c.y - rh * 0.97f, 2 * rw * 0.97f, 2 * rh * 0.97f);
        g.reduceClipRegion(glass);
    }
    auto motes = [&](int n, float speed, float size, float alpha, float drift, int seed) {
        for (int i = 0; i < n; ++i) {            /* motes at one depth: far ones small and slow */
            const float ph = (float)(i * 41 + seed * 17) * 1.37f, sp = speed * (0.7f + 0.6f * (float)((i * 7 + seed) % 5) / 5.0f);
            const float yy = c.y + rh - std::fmod(t * sp + ph * 9.0f, rh * 2.0f);
            const float xx = c.x + std::sin(ph) * rw * 0.85f + drift * std::sin(t * 0.4f + ph);
            g.setColour(juce::Colour(0xffd8ffb0).withAlpha(alpha));
            g.fillEllipse(xx - size * 0.5f, yy - size * 0.5f, size, size);
        }
    };
    motes(36, 4.0f, 1.2f, 0.22f, 2.0f, 1);       /* far */
    {   /* the brain floats: drifts, turns a hair, breathes with the heart */
        const float per = 1.15f, tau = std::fmod(t, per);
        const float heart = std::exp(-std::pow((tau - 0.05f) / 0.09f, 2.0f)) + 0.5f * std::exp(-std::pow((tau - 0.3f) / 0.1f, 2.0f));
        const auto bc = SP(401.0f + 3.5f * std::sin(t * 0.31f) + 1.5f * std::sin(t * 0.73f), 330.0f + 5.0f * std::sin(t * 0.23f + 1.0f) + 1.2f * std::sin(t * 0.61f));
        const float sc = (1.0f + 0.012f * heart + 0.008f * std::sin(t * 0.5f)) * 0.5f;
        const auto &bi = sk.brain;
        g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
        g.drawImageTransformed(bi, juce::AffineTransform::translation(-bi.getWidth() * 0.5f, -bi.getHeight() * 0.5f)
                                       .rotated(0.035f * std::sin(t * 0.19f))
                                       .scaled(sc * KX, sc * KY)
                                       .translated(bc.x, bc.y));
    }
    if (fresh) {   /* light through moving water: caustics, slow */
        juce::Image::BitmapData cd(sk.caustic, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                const float X = (float)x, Y = (float)y;
                const float a = std::sin(X * 0.11f + t * 0.35f + 1.6f * std::sin(Y * 0.07f - t * 0.22f));
                const float b = std::sin(Y * 0.10f - t * 0.28f + 1.6f * std::sin(X * 0.08f + t * 0.19f));
                float v = 1.0f - std::abs(a * b);
                v = v * v * v * v * v * v * v * v;
                const float al = v * 0.22f;
                ((juce::PixelARGB *)cd.getPixelPointer(x, y))->setARGB((juce::uint8)(al * 255), (juce::uint8)(al * 210), (juce::uint8)(al * 255), (juce::uint8)(al * 160));
            }
    }
    g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
    g.drawImage(sk.caustic, R(c.x - rw, c.y - rh, 2 * rw, 2 * rh), juce::RectanglePlacement::stretchToFit);
    motes(22, 9.0f, 2.0f, 0.32f, 4.0f, 2);       /* middle */
    motes(8, 18.0f, 3.6f, 0.16f, 8.0f, 3);       /* near: bigger, faster, soft */
}

/* a knob turned for real: its body (and the chrome) turns; the room's light and its highlights stay where they are;
 * it breathes a little, each its own way */
void Panel::drawTurnedKnob(juce::Graphics &g, Skin &sk, const Knob &k, float angle)
{
    Skin::Turn &t = sk.turn[k.spr];
    if (t.n == 0)
        return;
    const float seed = (float)k.spr * 1.7f;
    const float breathe = 1.0f + 0.010f * std::sin(tsec * (1.1f + 0.13f * (float)k.spr) + seed);
    const float a = angle + 0.012f * std::sin(tsec * 0.7f + seed);
    if (std::abs(angle - t.lastA) > 0.003f) {   /* (rebuilt only when it is turned; the breathing is a cheap scale below) */
        t.lastA = angle;
        const int n = t.n;
        const float c = (float)n * 0.5f, ca = std::cos(-angle), sa = std::sin(-angle);
        juce::Image::BitmapData bd(t.out, juce::Image::BitmapData::writeOnly);
        organic::parallelRows(n, [&](int y) {
            auto *row = bd.getLinePointer(y);
            for (int x = 0; x < n; ++x) {
                const float px0 = (float)x + 0.5f - c, py0 = (float)y + 0.5f - c;
                float sx = c + px0 * ca - py0 * sa - 0.5f, sy = c + px0 * sa + py0 * ca - 0.5f;
                auto *px = (juce::PixelARGB *)(row + x * bd.pixelStride);
                if (sx < 0.0f || sy < 0.0f || sx >= (float)n - 1.001f || sy >= (float)n - 1.001f) {
                    px->setARGB(0, 0, 0, 0);
                    continue;
                }
                const int ix = (int)sx, iy = (int)sy;
                const float ax = sx - (float)ix, ay = sy - (float)iy;
                float v[4];
                for (int ch = 0; ch < 4; ++ch) {
                    auto at = [&](int xx, int yy) { return t.rgba[(size_t)(yy * n + xx) * 4 + (size_t)ch]; };
                    v[ch] = (at(ix, iy) * (1 - ax) + at(ix + 1, iy) * ax) * (1 - ay) + (at(ix, iy + 1) * (1 - ax) + at(ix + 1, iy + 1) * ax) * ay;
                }
                auto L = [&](int xx, int yy) { return t.light[(size_t)(yy * n + xx)]; };
                const float lq = (L(ix, iy) * (1 - ax) + L(ix + 1, iy) * ax) * (1 - ay) + (L(ix, iy + 1) * (1 - ax) + L(ix + 1, iy + 1) * ax) * ay;
                const float ratio = juce::jlimit(0.4f, 2.5f, L(x, y) / lq);   /* the light where it is now, not where it came from */
                const float al = v[3];
                px->setARGB((juce::uint8)(al * 255.0f), (juce::uint8)(juce::jmin(al, v[0] * ratio) * 255.0f),
                            (juce::uint8)(juce::jmin(al, v[1] * ratio) * 255.0f), (juce::uint8)(juce::jmin(al, v[2] * ratio) * 255.0f));
            }
        });
    }
    const float w = (float)t.n * 0.5f * KX * breathe, h = (float)t.n * 0.5f * KY * breathe;
    juce::ignoreUnused(a);
    const R r(k.cx - w * 0.5f, k.cy - h * 0.5f, w, h);
    g.setOpacity(1.0f);   /* (an image takes the last colour's alpha otherwise) */
    g.drawImage(t.out, r, juce::RectanglePlacement::stretchToFit);
    g.drawImage(t.spec, r, juce::RectanglePlacement::stretchToFit);   /* the room in its chrome: it does not turn */
}

/* where the live parts sit on the picture */
void Panel::skinKnobs(std::vector<Knob> &k) const
{
    const int t = proc.picked.load();
    auto add = [&](int param, float x, float y, float r, int spr) {
        const auto c = SP(x, y);
        Knob kn{param, c.x, c.y, r * KX, 0, nullptr};
        kn.spr = spr;
        k.push_back(kn);
    };
    add(gp(G_MASS), 668, 478, 62, 4);
    add(gp(G_CHAOS), 543, 597, 62, 5);
    const int sp[3] = {TP_LEVEL, TP_LEN, TP_LINK};
    for (int i = 0; i < 3; ++i)
        add(tp(t, sp[i]), 1490, 322 + (float)i * 110, 34, 6 + i);
    auto ps = tabParams(tab, t);
    for (int i = 0; i < 4; ++i)
        if (ps[(size_t)i] >= 0)
            add(ps[(size_t)i], KNOBX[i], 393, 60, i);
}

void Panel::skinButtons(std::vector<Button> &b) const
{
    auto circ = [](float x, float y, float r) { return SR(x, y, 2 * r, 2 * r); };
    b.push_back({B_PLAY, circ(125, 105, 28), true});
    b.push_back({B_STOP, circ(121, 55, 16), true});
    b.push_back({B_PREV, circ(77, 105, 18), true});
    b.push_back({B_NEXT, circ(171, 105, 18), true});
    b.push_back({B_PERFORM, circ(125, 152, 16), true});
    for (int i = 0; i < NTABS; ++i)
        b.push_back({B_TAB0 + i, SR(TABX[i], 207, 74, 32), false});
    for (int i = 0; i < 8; ++i) {
        b.push_back({B_INST0 + i, circ(INSTX[i], 763, 42), true});
        b.push_back({B_MUTE0 + i, SR(INSTX[i], 820, 44, 16), false});
    }
    for (int i = 0; i < 16; ++i)
        b.push_back({B_STEP0 + i, SR(STEPX[i], 859, 60, 44), false});
    if (!proc.perform.load()) {
        for (int i = 0; i < 4; ++i)
            b.push_back({B_PAGE0 + i, SR(PAGEX[i], 859, 72, 38), false});
    } else {
        for (int i = 0; i < 5; ++i)
            b.push_back({B_XPAD0 + i, SR(1209 + (float)i * 62, 859, 58, 38), false});
    }
    b.push_back({B_PATNAME, SR(1329, 741, 250, 28), false});
    b.push_back({B_SAVE, SR(1213, 781, 70, 28), false});
    b.push_back({B_LOAD, SR(1320, 781, 70, 28), false});
    b.push_back({B_RESET, SR(1426, 781, 74, 28), false});
    b.push_back({B_UNDO, SR(1075, 553, 78, 26), false});     /* (in the screen, centred under the four knobs) */
    b.push_back({B_REDO, SR(1165, 553, 78, 26), false});
    b.push_back({B_ZLENS, SR(378, 124, 110, 20), false});
    b.push_back({B_ZPOD, SR(1000, 266, 340, 24), false});
}

juce::Rectangle<float> Panel::skinSection(int s)
{
    switch (s) {
    case S_LENS: return {0, 0, 700 * KX, 690 * KY};
    case S_POD: return {760 * KX, 150 * KY, 820 * KX, 490 * KY};
    default: return {0, 690 * KY, 1584 * KX, 300 * KY};
    }
}

/* a word in the picture's style: bold, acid green, a soft dark edge so it sits in the glass */
void Panel::skinText(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, float size, juce::Colour c,
                     juce::Justification j)
{
    text(g, s, r.translated(0.0f, 1.2f), size, juce::Colours::black.withAlpha(0.65f), j, true);
    text(g, s, r, size, c, j, true);
}

void Panel::paintSkin(juce::Graphics &g)
{
    auto &sk = skin;                             /* (held by the panel, let go with the last window: never a static) */
    g.drawImage(sk->bg, R(0, 0, W, H), juce::RectanglePlacement::stretchToFit);
    ++frameNo;
    paintLensLiquid(g, *sk);
    paintAcid(g, *sk);
    paintFlow(g, *sk);
    paintDrops(g, *sk);
    const int t = proc.picked.load(), slot = proc.getCurrentProgram();

    /* the lens: the pattern, the clock, the last knob (or MASS and CHAOS) */
    {
        skinText(g, juce::String(slot + 1).paddedLeft('0', 2) + "  " + proc.slotName(slot), SR(391, 184, 300, 30), 21, GREEN);
        juce::String clock = "- " + juce::String(juce::roundToInt(proc.bpmNow.load())) + " BPM  ";
        clock += proc.hostPlaying.load() ? (!proc.hostArmed() ? "HOST STOPPED" : proc.hostWait.load() ? "HOST > IN" : "HOST")
                                         : proc.playing.load() ? "PLAYING" : "STOPPED";
        clock += proc.nextPending.load() ? "  > NEXT -" : " -";
        skinText(g, clock, SR(393, 208, 260, 20), 12, juce::Colour(0xffd8ffc0));
        juce::String big, small;
        if (lastTouched >= 0 && juce::Time::getMillisecondCounter() - touchedAt < 2500) {
            big = valueText(lastTouched, proc.value(lastTouched));
            small = (lastTouched < NINST * NTP ? juce::String(INST[lastTouched / NTP].name) + " " : juce::String()) + shortName(lastTouched);
        } else {
            big = valueText(gp(G_MASS), proc.value(gp(G_MASS))) + " - " + valueText(gp(G_CHAOS), proc.value(gp(G_CHAOS)));
            small = "MASS - CHAOS";
        }
        skinText(g, big, SR(403, 484, 320, 34), 22, GREEN);
        skinText(g, small, SR(403, 509, 240, 18), 12, juce::Colour(0xffe0ffd0));
        skinText(g, "SPRING WEB", SR(378, 124, 110, 16), 10, juce::Colour(0xffc8e8b8).withAlpha(0.85f));
    }

    /* the transport: PLAY lit while it runs, PERFORM lit when on */
    if (proc.playing.load() || (proc.hostPlaying.load() && proc.hostArmed() && !proc.hostWait.load())) {
        const auto c = SP(125, 105);
        juce::ColourGradient gl(GREEN.withAlpha(0.45f), c.x, c.y, GREEN.withAlpha(0.0f), c.x, c.y + 30, true);
        g.setGradientFill(gl);
        g.fillEllipse(c.x - 30, c.y - 30, 60, 60);
    }
    if (proc.perform.load()) {
        const auto c = SP(125, 152);
        g.setColour(col::amber.withAlpha(0.8f));
        g.drawEllipse(c.x - 14, c.y - 12, 28, 24, 1.8f);
    }

    /* the tabs: the lit pill under the open one, the names */
    for (int i = 0; i < NTABS; ++i) {
        const auto r = SR(TABX[i], 207, 70, 30);
        const bool on = !studio && i == tab;
        if (on)
            g.drawImage(sk->tabOn, r, juce::RectanglePlacement::stretchToFit);
        skinText(g, TAB_NAME[i], r, 12, on ? GREEN_D : GREEN);
    }
    skinText(g, "> " + juce::String(INST[t].name) + " - " + INST_LINE[t], R(828 * KX, 256 * KY, 600 * KX, 20 * KY), 13, GREEN,
             juce::Justification::centredLeft);

    /* the knobs: their glass turns with the value, a light on the chrome shows where; names and values */
    for (const auto &k : knobs()) {
        if (k.spr < 0)
            continue;
        const float v01 = proc.param(k.param)->getValue(), a = -2.36f + 4.72f * v01;
        drawTurnedKnob(g, *sk, k, a);
        if (k.spr == 4 || k.spr == 5)            /* its name stays upright */
            skinText(g, k.spr == 4 ? "MASS" : "CHAOS", SR(k.spr == 4 ? 668 : 543, k.spr == 4 ? 520 : 643, 90, 20), 14,
                     juce::Colour(0xfff0fff0));
        int mode;
        float orb;
        const float pl = juce::jlimit(0.0f, 1.0f, pulse(k.param, tsec, mode, orb));
        const float rr = k.r * (k.spr == 4 || k.spr == 5 ? 0.62f : 0.86f);
        const juce::Point<float> o(k.cx + std::sin(a) * rr, k.cy - std::cos(a) * rr);
        juce::ColourGradient dot(GREEN.withAlpha(0.9f), o.x, o.y, GREEN.withAlpha(0.0f), o.x, o.y + 7, true);
        g.setGradientFill(dot);
        g.fillEllipse(o.x - 7, o.y - 7, 14, 14);
        g.setColour(juce::Colour(0xffeaffd8).withAlpha(0.6f + 0.4f * pl));
        g.fillEllipse(o.x - 2.2f, o.y - 2.2f, 4.4f, 4.4f);
        if (k.spr < 4) {
            const float x = KNOBX[k.spr];
            skinText(g, shortName(k.param), SR(x, 474, 150, 20), 14, juce::Colour(0xffe0ffd0));
            skinText(g, valueText(k.param, proc.value(k.param)), SR(x, 507, 124, 24), 16, GREEN);
        }
    }
    {   /* a tab with fewer than four knobs: the empty sockets go dark */
        auto ps = tabParams(tab, t);
        for (int i = 0; i < 4; ++i)
            if (ps[(size_t)i] < 0) {
                const auto c = SP(KNOBX[i], 393);
                g.setColour(juce::Colours::black.withAlpha(0.72f));
                g.fillEllipse(c.x - 50, c.y - 50, 100, 100);
            }
    }

    /* the instruments: the picked one in its cyan ring, a hit lights the glass, muted ones sleep */
    const uint32_t mu = proc.mutes.load();
    for (int i = 0; i < NINST; ++i) {
        const auto c = SP(INSTX[i], 763);
        const float e = juce::jlimit(0.0f, 1.0f, proc.env[i].load() * 1.8f);
        const bool muted = (mu >> i) & 1u;
        if (e > 0.01f && !muted) {
            juce::ColourGradient gl(GREEN.withAlpha(0.55f * e), c.x, c.y, GREEN.withAlpha(0.0f), c.x, c.y + 36, true);
            g.setGradientFill(gl);
            g.fillEllipse(c.x - 36, c.y - 36, 72, 72);
        }
        if (muted) {
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.fillEllipse(c.x - 33, c.y - 33, 66, 66);
            skinText(g, "MUTE", SR(INSTX[i], 820, 44, 14), 9, juce::Colour(0xffff6a3a));
        }
        if (i == t) {
            const auto r = SR(INSTX[i], 763, (float)sk->ring.getWidth(), (float)sk->ring.getHeight());
            g.drawImage(sk->ring, r, juce::RectanglePlacement::stretchToFit);
        }
    }

    /* the steps: lit cells, the one playing in cyan; or PERFORM's pads */
    const bool perf = proc.perform.load();
    const int page = proc.stepPage.load();
    const pattern_t pat = proc.slotCopy(slot);
    const int len = pat.tr[t].len, now = proc.trackStep[t].load();
    const uint32_t held = proc.padsHeld.load();
    for (int i = 0; i < 16; ++i) {
        const auto c = SP(STEPX[i], 859);
        int st = 0;
        bool here = false;
        if (perf)
            st = (held >> i) & 1u ? 2 : 0;
        else {
            const int s = page * 16 + i;
            st = s < len && s < 64 ? (step_acc(&pat.tr[t], s) ? 2 : step_on(&pat.tr[t], s) ? 1 : 0) : 0;
            here = now >= 0 && now == s;
            if (s >= len) {
                g.setColour(juce::Colours::black.withAlpha(0.5f));
                g.fillEllipse(c.x - 20, c.y - 18, 40, 36);
            }
        }
        if (st > 0) {
            const juce::Image &im = sk->stepOn[i % 3];
            g.setOpacity(st == 2 ? 1.0f : 0.72f);
            g.drawImage(im, SR(STEPX[i], 859, (float)im.getWidth(), (float)im.getHeight()), juce::RectanglePlacement::stretchToFit);
            g.setOpacity(1.0f);
        }
        if (here) {
            juce::ColourGradient gl(col::amber.withAlpha(0.6f), c.x, c.y, col::amber.withAlpha(0.0f), c.x, c.y + 26, true);
            g.setGradientFill(gl);
            g.fillEllipse(c.x - 26, c.y - 26, 52, 52);
            g.setColour(col::amber.withAlpha(0.9f));
            g.drawEllipse(c.x - 19, c.y - 17, 38, 34, 1.6f);
        }
    }
    static const char *const PADS_SHORT[5] = {"DROP", "GATE", "HALF", "LO-FI", "THROW"};
    if (!perf) {
        for (int i = 0; i < 4; ++i) {
            const auto r = SR(PAGEX[i], 859, 70, 36);
            const bool on = i == page, used = i * 16 < len;
            if (on)
                g.drawImage(sk->pageOn, r, juce::RectanglePlacement::stretchToFit);
            skinText(g, juce::String(i * 16 + 1) + "-" + juce::String(i * 16 + 16), r, 12,
                     on ? GREEN_D : used ? GREEN : juce::Colour(0xffd0e8c8).withAlpha(0.75f));
        }
        for (int i = 0; i < 2; ++i) {            /* UNDO, REDO: glass pills in the screen */
            const R b = SR(1075.0f + 90.0f * (float)i, 553, 78, 26);
            const bool can = i == 0 ? proc.history.canUndo() : proc.history.canRedo();
            g.setColour(juce::Colour(0xff031005).withAlpha(0.85f));
            g.fillRoundedRectangle(b, b.getHeight() * 0.5f);
            g.setColour(GREEN.withAlpha(can ? 0.6f : 0.25f));
            g.drawRoundedRectangle(b.reduced(0.6f), b.getHeight() * 0.5f, 1.1f);
            skinText(g, i == 0 ? "UNDO" : "REDO", b, 12, GREEN.withAlpha(can ? 1.0f : 0.4f));
        }
        skinText(g, "LENGTH " + juce::String(len), SR(1340, 823, 160, 16), 11, juce::Colour(0xffe0ffd0));
    } else {
        for (int i = 0; i < 5; ++i) {
            const auto r = SR(1209 + (float)i * 62, 859, 56, 34);
            const bool on = (held >> (16 + i)) & 1u;
            if (on)
                g.drawImage(sk->pageOn, r, juce::RectanglePlacement::stretchToFit);
            skinText(g, PADS_SHORT[i], r, 9.5f, on ? GREEN_D : col::amber);
        }
        skinText(g, "PERFORM", SR(1340, 823, 160, 16), 11, col::amber);
    }
    skinText(g, "PATTERN " + juce::String(slot + 1).paddedLeft('0', 2) + "/" + juce::String(NPATTERNS) + "   " + proc.slotName(slot)
                    + (proc.slotEdited() ? " *" : ""),
             SR(1329, 741, 300, 26), 16, GREEN);
}
