/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "Look.h"
#include "BinaryData.h"
#include "Organic.h"
#include <cmath>
#include <random>
#include "../../common/SwtdPicture.h"

namespace cui
{
using P = juce::Point<float>;

/* the masks the same drawing makes (ui/Organic.h): what is body, raised, sunk, a control's place */
enum { M_NONE, M_BODY, M_RAISED, M_RECESS, M_KEEP };
static thread_local int gMask = M_NONE, gRaised = 0;
static bool maskFill(juce::Graphics &g, const juce::Path &p, bool recess = false)
{
    if (gMask == M_NONE)
        return false;
    if (gMask == M_BODY || (gMask == M_RAISED && gRaised > 0) || (gMask == M_RECESS && recess)) {
        g.setColour(juce::Colours::white);
        g.fillPath(p);
    }
    return true;
}

juce::Path Look::organify(const juce::Path &src, float amp, uint32_t seed)
{
    std::vector<P> pts;
    for (juce::PathFlatteningIterator it(src, {}, 0.6f); it.next();)
        pts.push_back({it.x2, it.y2});
    juce::Path out;
    const size_t n = pts.size();
    if (n < 3)
        return src;
    /* along the outline: slow swells, a few lumps, a fine tremor */
    float len = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const P a = pts[i], b = pts[(i + 1) % n], c = pts[(i + n - 1) % n];
        const P t = b - c;
        const float tl = std::max(1e-3f, t.getDistanceFromOrigin());
        const P nrm(t.y / tl, -t.x / tl);
        len += a.getDistanceFrom(c);
        const float o = amp * (0.75f * (organic::fbm(len * 0.012f, 0.3f, 3, seed) - 0.5f) * 2.0f
                               + 0.35f * (organic::fbm(len * 0.06f, 4.1f, 2, seed + 9) - 0.5f) * 2.0f);
        const P q = a + nrm * o;
        if (i == 0)
            out.startNewSubPath(q);
        else
            out.lineTo(q);
    }
    out.closeSubPath();
    return out;
}

/* ---------------------------------------------------- nature's geometry --- */
static constexpr float PHI = 1.6180339887f, GOLDEN_ANGLE = 2.3999632297f;   /* (137.5 degrees) */
static constexpr float GOLDEN_B = 0.30634896f;                               /* a golden spiral's growth a radian */

/* a shell grown as a nautilus grows: its radius rising along a logarithmic curve, a step where the new whorl meets
 * the old (rot: where that step is) */
static juce::Path nautilus(P c, float R, float rot, float k, float squash)
{
    juce::Path p;
    const float e2 = std::exp(k * juce::MathConstants<float>::twoPi) - 1.0f;
    for (int i = 0; i <= 240; ++i) {
        const float th = (float)i / 240.0f * juce::MathConstants<float>::twoPi;
        const float f = (std::exp(k * th) - 1.0f) / e2, r = R * (0.88f + 0.22f * f);
        const P q(c.x + r * std::cos(th + rot), c.y + r * squash * std::sin(th + rot));
        if (i == 0)
            p.startNewSubPath(q);
        else
            p.lineTo(q);
    }
    p.closeSubPath();
    return p;
}
/* an egg (the aperture's shape), its blunt end at rot */
static juce::Path egg(P c, float a, float b, float k, float rot)
{
    juce::Path p;
    for (int i = 0; i <= 200; ++i) {
        const float th = (float)i / 200.0f * juce::MathConstants<float>::twoPi;
        const float x = a * std::cos(th), y = b * std::sin(th) * (1.0f + k * std::cos(th));
        const P q(c.x + x * std::cos(rot) - y * std::sin(rot), c.y + x * std::sin(rot) + y * std::cos(rot));
        if (i == 0)
            p.startNewSubPath(q);
        else
            p.lineTo(q);
    }
    p.closeSubPath();
    return p;
}
/* a golden spiral (the ammonite's chambers), from r0 out over the turns */
static juce::Path goldenSpiral(P c, float r0, float turns, float rot)
{
    juce::Path p;
    const int n = (int)(turns * 120.0f);
    for (int i = 0; i <= n; ++i) {
        const float th = (float)i / 120.0f * juce::MathConstants<float>::twoPi, r = r0 * std::exp(GOLDEN_B * th * 0.5f);
        const P q(c.x + r * std::cos(th + rot), c.y + r * std::sin(th + rot));
        if (i == 0)
            p.startNewSubPath(q);
        else
            p.lineTo(q);
    }
    return p;
}
/* a tree's growth: a vein forks, each child shorter by the golden ratio, turned by a little more than it was */
static void branch(std::vector<std::pair<juce::Path, float>> &out, P a, float ang, float len, float wd, int depth, uint32_t &s)
{
    auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
    juce::Path p;
    p.startNewSubPath(a);
    P q = a;
    const int seg = 6;
    for (int k = 1; k <= seg; ++k) {             /* (a vein wanders) */
        ang += (rnd() - 0.5f) * 0.35f;
        q = q + P(std::cos(ang), std::sin(ang)) * (len / seg);
        p.lineTo(q);
    }
    out.push_back({p, wd});
    if (depth <= 0)
        return;
    const float spread = 0.38f + 0.25f * rnd();
    branch(out, q, ang - spread, len / PHI * (0.9f + 0.2f * rnd()), wd * 0.68f, depth - 1, s);
    if (rnd() < 0.8f)
        branch(out, q, ang + spread * (0.8f + 0.4f * rnd()), len / PHI * (0.8f + 0.2f * rnd()), wd * 0.6f, depth - 1, s);
}

Look::Look()
{
    bold = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
    semi = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);

    using namespace geo;
    {
        /* the lens: a nautilus's shell; its glass the aperture, an egg, a lip of metal grown over its rim */
        lensBody = organify(nautilus({LX + 6, LY + 4}, LR + 4, 2.2f, 0.34f, 0.93f), 6.0f, 3u);
        lcdPath = organify(egg({LX + 4, LY - 2}, LCD_R + 16, LCD_R - 6, 0.13f, -0.42f), 8.0f, 17u);
        dispPath = organify(egg({LX + 8, LY - 6}, LCD_R - 2, LCD_R - 24, 0.16f, -0.36f), 11.0f, 19u);
        clusterPath = organify(nautilus({TX, TY}, TR + 4, 0.9f, 0.4f, 0.95f), 4.0f, 5u);
        /* the veins: trees of light growing out of the glass into the metal and on */
        uint32_t s = 0x5EEDu;
        for (int n = 0; n < 9; ++n) {
            const float th = (float)n * GOLDEN_ANGLE;   /* (round the rim at the golden angle: never evenly) */
            const P from(LX + (LCD_R + 8) * std::cos(th), LY + (LCD_R - 4) * std::sin(th));
            branch(veinTree, from, th, 46.0f + 20.0f * (float)(n % 3), 4.2f, 4, s);
        }
        juce::Path t;
        t.addRoundedRectangle(POD.getX() + 40, POD.getY() + 24, POD.getWidth() - 80, 46, 23);
        tabPath = organify(t, 4.0f, 29u);
        juce::Path w;
        w.addRoundedRectangle(SEQ.getRight() - 400, SEQ.getY() + 26, 360, 82, 41);
        patPath = organify(w, 6.0f, 31u);
        juce::Path f;
        f.addRoundedRectangle(POD.getX() + 36, POD.getY() + 86, POD.getWidth() - 150, POD.getHeight() - 130, 30);
        fieldPath = organify(f, 7.0f, 41u);
    }
    /* the arm: from the lens's shoulder up and over to the pod, a swoosh that thins */
    armPath.startNewSubPath(LX - 20, LY - LR + 10);
    armPath.cubicTo(LX + 230, LY - LR - 70, 640, 70, 760, 128);
    armPath.lineTo(752, 176);
    armPath.cubicTo(640, 120, LX + 240, LY - LR - 10, LX + 40, LY - LR + 52);
    armPath.closeSubPath();
    {   /* the pod: a slab whose left edge bulges where the arm grows in */
        auto r = POD;
        podPath.startNewSubPath(r.getX() + 70, r.getY());
        podPath.lineTo(r.getRight() - 80, r.getY());
        podPath.quadraticTo(r.getRight(), r.getY(), r.getRight(), r.getY() + 80);
        podPath.lineTo(r.getRight(), r.getBottom() - 100);
        podPath.quadraticTo(r.getRight(), r.getBottom(), r.getRight() - 100, r.getBottom());
        podPath.lineTo(r.getX() + 110, r.getBottom());
        podPath.quadraticTo(r.getX() - 10, r.getBottom(), r.getX() - 6, r.getBottom() - 110);
        podPath.cubicTo(r.getX() - 40, r.getY() + 250, r.getX() + 20, r.getY() + 120, r.getX() - 10, r.getY() + 70);
        podPath.quadraticTo(r.getX() - 6, r.getY(), r.getX() + 70, r.getY());
        podPath.closeSubPath();
        podPath = organify(podPath, 11.0f, 7u);
    }
    {   /* the sequencer's pod: long, its ends rounded like a seed */
        auto r = SEQ;
        seqPath.startNewSubPath(r.getX() + 90, r.getY());
        seqPath.lineTo(r.getRight() - 60, r.getY());
        seqPath.quadraticTo(r.getRight(), r.getY(), r.getRight(), r.getY() + 60);
        seqPath.lineTo(r.getRight(), r.getBottom() - 70);
        seqPath.quadraticTo(r.getRight(), r.getBottom(), r.getRight() - 80, r.getBottom());
        seqPath.lineTo(r.getX() + 120, r.getBottom());
        seqPath.quadraticTo(r.getX(), r.getBottom(), r.getX(), r.getBottom() - 100);
        seqPath.lineTo(r.getX(), r.getY() + 70);
        seqPath.quadraticTo(r.getX(), r.getY(), r.getX() + 90, r.getY());
        seqPath.closeSubPath();
        seqPath = organify(seqPath, 9.0f, 13u);
    }
    /* the veins: along the arm, round the lens, along the pods' edges */
    {
        juce::Path v;
        v.startNewSubPath(LX + 10, LY - LR + 32);
        v.cubicTo(LX + 230, LY - LR - 30, 640, 98, 752, 150);
        veins.push_back(v);
        juce::Path s;
        s.startNewSubPath(SEQ.getX() + 120, SEQ.getBottom() - 12);
        s.lineTo(SEQ.getRight() - 90, SEQ.getBottom() - 12);
        veins.push_back(s);
        juce::Path q;
        q.startNewSubPath(POD.getRight() - 12, POD.getY() + 90);
        q.lineTo(POD.getRight() - 12, POD.getBottom() - 110);
        veins.push_back(q);
    }
}

juce::Font Look::font(float size, bool b) const
{
    return juce::Font(juce::FontOptions(b ? bold : semi).withHeight(size));
}

/* ------------------------------------------------------------- materials --- */
void Look::smokedChrome(juce::Graphics &g, const juce::Path &p, juce::Rectangle<float> b, float bright)
{
    if (maskFill(g, p))
        return;
    auto c = [bright](juce::uint32 v) { return juce::Colour(v).withMultipliedBrightness(bright); };
    /* old metal: olive-grey, worn, centuries of hands on it (the dark mirror long gone dull) */
    juce::ColourGradient gr(c(0xff7c7a68), b.getX(), b.getY(), c(0xff0d0d0a), b.getX(), b.getBottom(), false);
    gr.addColour(0.12, c(0xff2c2b23));
    gr.addColour(0.30, c(0xff8a8672));
    gr.addColour(0.34, c(0xff38362c));
    gr.addColour(0.55, c(0xff191812));
    gr.addColour(0.80, c(0xff47443a));
    g.setGradientFill(gr);
    g.fillPath(p);
    {   /* the lamp, upper right: a soft streak, only where the surface faces it */
        juce::Graphics::ScopedSaveState s(g);
        g.reduceClipRegion(p);
        juce::ColourGradient lamp(juce::Colours::white.withAlpha(0.22f), b.getRight() - b.getWidth() * 0.22f,
                                  b.getY() + b.getHeight() * 0.12f, juce::Colours::transparentWhite,
                                  b.getRight() - b.getWidth() * 0.22f, b.getY() + b.getHeight() * 0.5f, true);
        g.setGradientFill(lamp);
        g.fillEllipse(b.getRight() - b.getWidth() * 0.5f, b.getY() - b.getHeight() * 0.1f, b.getWidth() * 0.55f,
                      b.getHeight() * 0.45f);
        /* the key light's rim: the top edge lit */
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.strokePath(p, juce::PathStrokeType(1.6f), juce::AffineTransform::translation(0.0f, 1.2f));
    }
    g.setColour(juce::Colours::black.withAlpha(0.9f));
    g.strokePath(p, juce::PathStrokeType(2.0f));
}

/* ribs across a path from t0 to t1 (of its length): rounded bone ridges, lit from above */
void Look::ribs(juce::Graphics &g, const juce::Path &along, float width, float spacing, float t0, float t1)
{
    const float len = along.getLength();
    ++gRaised;
    for (float d = t0 * len; d <= t1 * len; d += spacing) {
        const P a = along.getPointAlongPath(d), b = along.getPointAlongPath(juce::jmin(d + 1.0f, len));
        const float ang = std::atan2(b.y - a.y, b.x - a.x);
        juce::Path r;
        r.addRoundedRectangle(-spacing * 0.32f, -width * 0.5f, spacing * 0.64f, width, spacing * 0.3f);
        r.applyTransform(juce::AffineTransform::rotation(ang).translated(a));
        const auto bb = r.getBounds();
        juce::ColourGradient gr(juce::Colour(0xff6f7377), bb.getX(), bb.getY(), juce::Colour(0xff0a0b0c), bb.getX(),
                                bb.getBottom(), false);   /* (the ribs: dark steel bands) */
        gr.addColour(0.45, juce::Colour(0xff2a2d30));
        if (maskFill(g, r))
            continue;
        g.setGradientFill(gr);
        g.fillPath(r);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.strokePath(r, juce::PathStrokeType(1.0f));
    }
    --gRaised;
}

/* a cable: a dark sinew with ringed segments and a sheen along its top */
void Look::cable(juce::Graphics &g, P a, P c1, P c2, P b, float thick, juce::Colour tint)
{
    juce::Path p;
    p.startNewSubPath(a);
    p.cubicTo(c1, c2, b);
    if (gMask != M_NONE) {
        if (gMask == M_BODY) {
            g.setColour(juce::Colours::white);
            g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        return;
    }
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.strokePath(p, juce::PathStrokeType(thick + 6.0f), juce::AffineTransform::translation(0, 6));
    g.setColour(juce::Colour(0xff0c1012));
    g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(tint.withAlpha(0.35f));
    g.strokePath(p, juce::PathStrokeType(thick * 0.55f), juce::AffineTransform::translation(0, -thick * 0.12f));
    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.strokePath(p, juce::PathStrokeType(thick * 0.12f), juce::AffineTransform::translation(0, -thick * 0.3f));
    const float len = p.getLength();
    auto band = [&](float d, float w, float grow, juce::Colour col0) {   /* a ring round the cable at d */
        const P q = p.getPointAlongPath(d), q2 = p.getPointAlongPath(juce::jmin(d + 1.0f, len));
        const float ang = std::atan2(q2.y - q.y, q2.x - q.x);
        juce::Path r;
        r.addRoundedRectangle(-w * 0.5f, -thick * 0.5f * grow, w, thick * grow, w * 0.4f);
        r.applyTransform(juce::AffineTransform::rotation(ang).translated(q));
        const auto bb = r.getBounds();
        juce::ColourGradient gg(col0.brighter(0.6f), bb.getX(), bb.getY(), juce::Colour(0xff060606), bb.getX(), bb.getBottom(), false);
        gg.addColour(0.4, col0);
        g.setGradientFill(gg);
        g.fillPath(r);
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.strokePath(r, juce::PathStrokeType(0.8f));
    };
    /* the couplings at both ends: bells, flared, banded */
    for (int e = 0; e < 2; ++e) {
        const float d0 = e == 0 ? 2.0f : len - 2.0f, dir = e == 0 ? 1.0f : -1.0f;
        for (int k = 0; k < 4; ++k)
            band(d0 + dir * (float)k * thick * 0.35f, thick * 0.32f, 1.9f - 0.22f * (float)k, juce::Colour(0xff4d4a3e));
    }
    /* coils: a stretch of tight rings now and then */
    for (float d = len * 0.3f; d < len * 0.75f; d += len * 0.45f)
        for (int k = 0; k < 7; ++k)
            band(d + (float)k * thick * 0.28f, thick * 0.18f, 1.25f, juce::Colour(0xff3a3c3e));
    for (float d = thick; d < len - thick; d += thick * 1.4f) {   /* the rings */
        const P q = p.getPointAlongPath(d), q2 = p.getPointAlongPath(d + 1.0f);
        const float ang = std::atan2(q2.y - q.y, q2.x - q.x) + juce::MathConstants<float>::halfPi;
        const P o(std::cos(ang) * thick * 0.5f, std::sin(ang) * thick * 0.5f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawLine(juce::Line<float>(q - o, q + o), 1.6f);
    }
}

/* a knuckle: where two modules grow together, rings of bone */
void Look::knuckle(juce::Graphics &g, P c, float rx, float ry, float angle)
{
    const juce::ScopedValueSetter<int> r(gRaised, gRaised + 1);
    for (int k = 3; k >= 0; --k) {
        const float f = 1.0f - 0.18f * (float)k;
        juce::Path e;
        e.addEllipse(-rx * f, -ry * f, rx * 2 * f, ry * 2 * f);
        e.applyTransform(juce::AffineTransform::rotation(angle).translated(c));
        smokedChrome(g, e, e.getBounds(), 0.8f + 0.1f * (float)(3 - k));
    }
}

void Look::socket(juce::Graphics &g, P c, float r)
{
    {
        juce::Path s;
        s.addEllipse(c.x - r, c.y - r, r * 2, r * 2);
        if (maskFill(g, s, true))
            return;
    }
    juce::ColourGradient gr(juce::Colours::black, c.x, c.y - r, juce::Colour(0xff4a555b), c.x, c.y + r, false);
    g.setGradientFill(gr);
    g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
    g.setColour(juce::Colour(0xff05080a));
    g.fillEllipse(c.x - r * 0.88f, c.y - r * 0.88f, r * 1.76f, r * 1.76f);
}

void Look::well(juce::Graphics &g, const juce::Path &p)
{
    if (maskFill(g, p, true))
        return;
    const auto b = p.getBounds();
    g.setColour(juce::Colours::black);
    g.fillPath(p);
    juce::ColourGradient gr(juce::Colour(0xff0a2e0a), b.getCentreX(), b.getCentreY() - b.getHeight() * 0.2f,
                            juce::Colour(0xff020803), b.getCentreX(), b.getBottom(), true);
    g.setGradientFill(gr);
    g.fillPath(p, juce::AffineTransform::scale(0.97f, 0.94f, b.getCentreX(), b.getCentreY()));
    g.setColour(juce::Colours::white.withAlpha(0.25f));   /* the bevel's lit lower lip */
    g.strokePath(p, juce::PathStrokeType(1.2f), juce::AffineTransform::translation(0, 1.5f));
    g.setColour(juce::Colours::black);
    g.strokePath(p, juce::PathStrokeType(3.0f));
}

/* ----------------------------------------------------------- the still panel --- */
juce::Image Look::renderBackground(float sc) const
{
    using namespace geo;
    const int w = juce::roundToInt(1440.0f * sc), h = juce::roundToInt(900.0f * sc);
    juce::Image img = swtd::picture(juce::Image::RGB, w, h, true);
    auto drawAll = [&](juce::Graphics &g) {
        if (gMask == M_KEEP) {               /* the controls' places: no slime, no deep skin there */
            g.setColour(juce::Colours::white);
            g.fillPath(dispPath);
            for (auto [x, y, r] : {std::tuple<float, float, float>{MX, MY, MR + 8}, {CX, CY, CR + 8}, {TX, TY, TR - 10}})
                g.fillEllipse(x - r, y - r, r * 2, r * 2);
            g.fillRoundedRectangle(POD.getX() + 30, POD.getY() + 18, POD.getWidth() - 60, POD.getHeight() - 30, 30);
            g.fillRoundedRectangle(SEQ.getX() + 20, SEQ.getY() + 18, SEQ.getWidth() - 40, SEQ.getHeight() - 36, 30);
            return;
        }
        if (gMask == M_NONE) {
        /* the hull behind: a dark ribbed wall, a teal haze from the lens */
        g.fillAll(juce::Colour(0xff020503));
        for (int i = 0; i < 48; ++i) {
            const float x = (float)i * 31.0f + 6.0f * std::sin((float)i * 1.7f);
            juce::ColourGradient rg(juce::Colour(0xff0d1a0f), x, 0, juce::Colour(0xff030704), x + 14, 0, false);
            g.setGradientFill(rg);
            juce::Path rib;
            rib.startNewSubPath(x, 0);
            rib.cubicTo(x + 24, 300, x - 18, 600, x + 8, 900);
            g.strokePath(rib, juce::PathStrokeType(13.0f));
        }
        juce::ColourGradient haze(juce::Colour(0x4434d018), LX, LY, juce::Colours::transparentBlack, LX + 700, LY, true);
        g.setGradientFill(haze);
        g.fillRect(0.0f, 0.0f, 1440.0f, 900.0f);
        }

        /* cables and sinews, behind the modules */
        cable(g, {LX - 150, LY + 190}, {LX - 230, 560}, {90, 600}, {140, 660}, 22.0f, col::teal);
        cable(g, {LX - 90, LY + 220}, {LX - 120, 620}, {300, 610}, {330, 655}, 15.0f, col::tealDim);
        cable(g, {1340, POD.getBottom() - 40}, {1400, 610}, {1330, 620}, {1300, 655}, 26.0f, col::amber.withAlpha(0.45f));
        cable(g, {POD.getX() + 120, POD.getBottom() - 10}, {POD.getX() + 90, 610}, {640, 600}, {600, 655}, 18.0f, col::teal);
        cable(g, {LX + 200, LY + 120}, {640, 420}, {660, 330}, {POD.getX() + 10, 330}, 14.0f, col::tealDim);
        cable(g, {TX + 40, TY + 70}, {170, 210}, {60, 260}, {LX - 235, LY - 20}, 12.0f, col::teal);

        /* the arm with its ribs, the knuckle where it grows into the pod */
        smokedChrome(g, armPath, armPath.getBounds(), 0.95f);
        {
            juce::Path spine;
            spine.startNewSubPath(LX + 60, LY - LR + 18);
            spine.cubicTo(LX + 240, LY - LR - 45, 640, 82, 745, 145);
            ribs(g, spine, 20.0f, 15.0f, 0.12f, 0.93f);
        }
        knuckle(g, {722, 152}, 42, 30, 0.5f);

        /* the transport cluster's knuckle onto the lens, the cluster */
        knuckle(g, {TX + 70, TY + 64}, 36, 24, 0.75f);
        smokedChrome(g, clusterPath, clusterPath.getBounds(), 1.05f);
        socket(g, {TX, TY}, TR - 16);

        /* the lens: a vertebral ring of teeth, the body, the bezel, the glass well */
        ++gRaised;
        for (int n = 1; n <= 34; ++n) {          /* thorns: at the golden angle round the shell, each its own size */
            const float a = (float)n * GOLDEN_ANGLE, f = (float)n * (PHI - 1.0f) - std::floor((float)n * (PHI - 1.0f));
            if (std::cos(a - 2.4f) > 0.86f)
                continue;                        /* (where the arm grows out) */
            const float len = 12.0f + 22.0f * f, wid = 7.0f + 8.0f * f, curl = 0.25f + 0.3f * f;
            juce::Path t;
            t.startNewSubPath(-wid, 0.0f);
            t.quadraticTo(-wid * 0.3f, -len * 0.6f, wid * curl * 2.0f, -len);
            t.quadraticTo(wid * 0.4f, -len * 0.45f, wid, 0.0f);
            t.closeSubPath();
            const float thr = std::fmod(a - 2.2f + 40.0f * juce::MathConstants<float>::twoPi, juce::MathConstants<float>::twoPi);
            const float fr = (std::exp(0.34f * thr) - 1.0f) / (std::exp(0.34f * juce::MathConstants<float>::twoPi) - 1.0f);
            const float rr = (LR + 4.0f) * (0.88f + 0.22f * fr) - 6.0f;   /* (on the shell's own edge) */
            t.applyTransform(juce::AffineTransform::rotation(a + juce::MathConstants<float>::halfPi).translated(LX + rr * std::cos(a), LY + rr * std::sin(a)));
            smokedChrome(g, t, t.getBounds(), 0.7f + 0.2f * f);
        }
        --gRaised;
        smokedChrome(g, lensBody, lensBody.getBounds(), 1.1f);
        {   /* the shell's chambers: golden spirals from its umbo, raised */
            ++gRaised;
            for (int k = 0; k < 3; ++k) {
                juce::Path sp = goldenSpiral({LX - 150, LY + 120}, 6.0f + 4.0f * (float)k, 2.6f, 0.8f + 2.1f * (float)k);
                juce::Path st;
                juce::PathStrokeType(5.0f - (float)k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath(st, sp);
                juce::Path clipped;
                {
                    juce::Graphics::ScopedSaveState ss(g);
                    g.reduceClipRegion(lensBody);
                    smokedChrome(g, st, st.getBounds(), 0.75f);
                }
            }
            /* the lip: metal grown over the glass's rim (between its well and the living glass) */
            juce::Path lip(lcdPath);
            lip.addPath(dispPath);
            lip.setUsingNonZeroWinding(false);
            well(g, lcdPath);
            smokedChrome(g, lip, lcdPath.getBounds(), 0.9f);
            --gRaised;
            well(g, dispPath);
        }
        /* the macro dials' sockets, ribbed collars */
        for (auto [x, y, r] : {std::tuple<float, float, float>{MX, MY, MR}, {CX, CY, CR}}) {
            ++gRaised;
            /* seeds as a sunflower sets them: the n-th at the golden angle, sqrt(n) out, growing as they go */
            const int N = r > 50 ? 64 : 40;
            for (int n = N; n >= 1; --n) {
                const float a = (float)n * GOLDEN_ANGLE, d = r + 7.0f + 3.0f * std::sqrt((float)n);
                const float sz = 1.6f + 0.42f * std::sqrt((float)n);
                if (d < r + 4.0f)
                    continue;
                juce::Path sd;
                sd.addEllipse(-sz * 0.8f, -sz, sz * 1.6f, sz * 2.0f);
                sd.applyTransform(juce::AffineTransform::rotation(a + juce::MathConstants<float>::halfPi).translated(x + d * std::cos(a), y + d * std::sin(a)));
                smokedChrome(g, sd, sd.getBounds(), 0.6f + 0.4f * (float)n / (float)N);
            }
            juce::Path c;
            c.addEllipse(x - r - 6, y - r - 6, (r + 6) * 2, (r + 6) * 2);
            c = organify(c, 3.5f, (uint32_t)(x * 7.0f));
            smokedChrome(g, c, c.getBounds(), 0.9f);
            --gRaised;
            socket(g, {x, y}, r + 2);
        }

        /* the pod */
        smokedChrome(g, podPath, POD, 1.0f);
        ribs(g, [&] { juce::Path s; s.startNewSubPath(POD.getX() + 4, POD.getY() + 110);
                      s.cubicTo(POD.getX() - 22, POD.getY() + 230, POD.getX() + 8, POD.getY() + 330, POD.getX() + 6, POD.getBottom() - 120); return s; }(),
             26.0f, 16.0f, 0.0f, 1.0f);
        {
            well(g, tabPath);
            const juce::Path &inner = fieldPath;   /* the knobs' field: a darker inset */
            if (gMask == M_RECESS) { g.setColour(juce::Colours::white.withAlpha(0.5f)); g.fillPath(inner); }
            if (gMask == M_NONE) {
            juce::ColourGradient ig(juce::Colour(0xff020604), 0, POD.getY() + 86, juce::Colour(0xff0a1c0c), 0,
                                    POD.getBottom() - 44, false);
            g.setGradientFill(ig);
            g.fillPath(inner);
            g.setColour(juce::Colours::white.withAlpha(0.16f));
            g.strokePath(inner, juce::PathStrokeType(1.0f), juce::AffineTransform::translation(0, 1.5f));
            }
        }
        for (int i = 0; i < 3; ++i)              /* the side column's sockets */
            socket(g, {POD.getRight() - 58, POD.getY() + 150 + (float)i * 100}, 30);

        /* the sequencer's pod: pads' sockets, the step rail, the pattern window */
        smokedChrome(g, seqPath, SEQ, 0.95f);
        for (int i = 0; i < 8; ++i)
            socket(g, {SEQ.getX() + 80 + (float)i * 118, SEQ.getY() + 66}, 40);
        {
            well(g, patPath);
            juce::Path rail;
            rail.addRoundedRectangle(SEQ.getX() + 30, SEQ.getY() + 128, SEQ.getWidth() - 60, 56, 28);
            if (gMask == M_RECESS) { g.setColour(juce::Colours::white); g.fillPath(rail); }
            if (gMask == M_NONE) {
            juce::ColourGradient rg(juce::Colours::black, 0, SEQ.getY() + 128, juce::Colour(0xff222b30), 0,
                                    SEQ.getY() + 184, false);
            g.setGradientFill(rg);
            g.fillPath(rail);
            }
        }
        knuckle(g, {SEQ.getX() + 4, SEQ.getY() + 112}, 18, 40, 0.0f);
        knuckle(g, {SEQ.getRight() - 4, SEQ.getY() + 112}, 18, 40, 0.0f);

        /* the veins' channels (dark grooves; the light in them moves) */
        for (const auto &[v, wd] : veinTree) {   /* the light veins: grooves, glowing faintly even at rest */
            if (gMask == M_RECESS) {
                g.setColour(juce::Colours::white);
                g.strokePath(v, juce::PathStrokeType(wd + 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                continue;
            }
            if (gMask != M_NONE)
                continue;
            g.setColour(juce::Colours::black.withAlpha(0.9f));
            g.strokePath(v, juce::PathStrokeType(wd + 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(col::tealDim.withAlpha(0.8f));
            g.strokePath(v, juce::PathStrokeType(wd * 0.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        for (const auto &v : veins) {
            if (gMask == M_RECESS) {
                g.setColour(juce::Colours::white);
                g.strokePath(v, juce::PathStrokeType(4.0f));
                continue;
            }
            if (gMask != M_NONE)
                continue;
            g.setColour(juce::Colours::black.withAlpha(0.85f));
            g.strokePath(v, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(col::tealDim.withAlpha(0.35f));
            g.strokePath(v, juce::PathStrokeType(1.6f));
        }
    };
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(sc));
        gMask = M_NONE;
        drawAll(g);
    }
    organic::Masks m;
    {   /* the light from inside: the glass, the veins */
        m.light = swtd::picture(juce::Image::SingleChannel, w, h, true);
        juce::Graphics g(m.light);
        g.addTransform(juce::AffineTransform::scale(sc));
        g.setColour(juce::Colours::white);
        g.fillPath(dispPath);
        for (const auto &[v, wd] : veinTree)
            g.strokePath(v, juce::PathStrokeType(wd * 0.8f));
    }
    for (auto [im, mode] : {std::pair<juce::Image *, int>{&m.body, M_BODY}, {&m.raised, M_RAISED}, {&m.recess, M_RECESS},
                            {&m.keep, M_KEEP}}) {
        *im = swtd::picture(juce::Image::SingleChannel, w, h, true);
        juce::Graphics g(*im);
        g.addTransform(juce::AffineTransform::scale(sc));
        gMask = mode;
        drawAll(g);
    }
    gMask = M_NONE;
    m.slimeAt = {{722, 175}, {TX + 70, TY + 85}, {LX - 60, LY + LR - 6}, {LX + 70, LY + LR - 14}, {LX + 190, LY + 165},
                 {POD.getX() + 160, POD.getBottom() - 2}, {POD.getRight() - 120, POD.getBottom() - 4},
                 {POD.getX() - 4, POD.getY() + 300}, {SEQ.getX() + 30, SEQ.getBottom() - 30},
                 {SEQ.getX() + 480, SEQ.getBottom() - 2}, {SEQ.getRight() - 300, SEQ.getBottom() - 2},
                 {SEQ.getRight() - 4, SEQ.getY() + 140}, {MX + 40, MY + 60}, {CX - 30, CY + 46}, {LX - 230, LY + 60}};
    m.strands = {{{LX + 150, LY + 205}, {POD.getX() + 40, POD.getBottom() - 60}}, {{LX - 120, LY + 225}, {SEQ.getX() + 150, SEQ.getY() + 4}},
                 {{POD.getX() + 260, POD.getBottom() - 4}, {POD.getX() + 330, SEQ.getY() + 2}},
                 {{POD.getRight() - 60, POD.getBottom() - 8}, {POD.getRight() - 20, SEQ.getY() + 3}},
                 {{TX + 50, TY + 70}, {LX - 200, LY - 130}}, {{MX + 50, MY + 30}, {POD.getX() - 6, MY + 20}}};
    organic::shade(img, m, sc, 0xC011A95Eu);
    {   /* the grain, the dust in the grooves, the fine scratches: from a seed */
        std::mt19937 rng(0x5EED1234u);
        std::uniform_real_distribution<float> U(0.0f, 1.0f);
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(sc));
        for (int i = 0; i < 900; ++i) {          /* dust: only on the chrome, off the controls (the grooves) */
            const P p(U(rng) * 1440.0f, U(rng) * 900.0f);
            const bool onBody = lensBody.contains(p) || podPath.contains(p) || seqPath.contains(p);
            const bool onControl = p.getDistanceFrom({LX, LY}) < LCD_R + 4 || POD.reduced(30, 80).contains(p)
                                   || (p.y > SEQ.getY() + 20 && p.y < SEQ.getY() + 190);
            if (!onBody || onControl)
                continue;
            g.setColour(juce::Colour(0xffd8d2c4).withAlpha(0.12f + 0.25f * U(rng)));
            const float r = 0.25f + 0.6f * U(rng);
            g.fillEllipse(p.x - r, p.y - r, r * 2, r * 2);
        }
        for (int i = 0; i < 700; ++i) {          /* scratches: centuries of them */
            const P p(U(rng) * 1440.0f, U(rng) * 900.0f);
            if (!(lensBody.contains(p) || podPath.contains(p) || seqPath.contains(p) || armPath.contains(p)))
                continue;
            if (p.getDistanceFrom({LX, LY}) < LCD_R + 6)
                continue;
            const float a = U(rng) * 3.14f, l = 3.0f + 40.0f * U(rng) * U(rng);
            g.setColour((U(rng) < 0.7f ? juce::Colours::white : juce::Colours::black).withAlpha(0.05f + 0.10f * U(rng)));
            g.drawLine(p.x, p.y, p.x + std::cos(a) * l, p.y + std::sin(a) * l, 0.5f);
        }
    }
    return img;
}
} // namespace cui
