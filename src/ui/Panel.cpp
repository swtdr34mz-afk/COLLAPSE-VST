/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
#include "Panel.h"
#include "../SwtdGesture.h"
#include "BinaryData.h"
#include "PluginProcessor.h"
#include "Organic.h"
#include <cmath>

static const juce::String DOT = juce::String::charToString((juce::juce_wchar)0x00B7);

namespace cui
{
static constexpr float PILL_X = 17.0f, PILL_DX = 66.0f, PILL_W = 62.0f;   /* SAVE LOAD RESET UNDO REDO under the pattern's name */
using namespace geo;
using namespace collapse;
using P = juce::Point<float>;
using R = juce::Rectangle<float>;

static const char *const TAB_NAME[Panel::NTABS] = {"SOUND", "ENGINE", "EXCITE", "MOTION", "WEB", "MASTER", "MUTATE", "MIX", "CLOCK"};
static const char *const INST_LINE[NINST] = {
    "a drum head: a heavy centre on a stiffening spring, a ring of six",
    "a head and eight wires under it: the rattle",
    "a metal plate of eight modes, tied by springs that give way",
    "a ball dropped on a small plate: a stutter that speeds up",
    "three masses tuned to wood, skin, metal or glass",
    "a string of sixteen masses, its pickup wobbling in time",
    "a sheet of metal: gong, plate or bell, swelling as it rings",
    "a string of twelve masses on a buzzing bridge, tuned"};

static juce::Colour instColour(int t)
{
    /* the late-90s future product: cyans and greens, ice and silver (no pink, no purple) */
    static const juce::uint32 C[NINST] = {0xff8cff2e, 0xffb6ff62, 0xffd8ffb0, 0xff6fe820, 0xffc8ff4a, 0xff4ad81a, 0xffa0f5c0, 0xffe0ff8a};
    return juce::Colour(C[t]);
}

/* every knob breathes its own way: 0 breathing, 1 a heartbeat, 2 a flicker, 3 a light that circles it; 0..1 now */
static float pulse(int param, float t, int &mode, float &orbit)
{
    const uint32_t s = (uint32_t)param * 2654435761u + 0x9E37u;
    mode = (int)((s >> 3) % 4u);
    const float f = 0.22f + (float)((s >> 7) % 100u) / 100.0f * 1.0f, ph = (float)((s >> 13) % 628u) / 100.0f;
    orbit = t * f * 6.283f + ph;
    switch (mode) {
    case 0: return 0.5f + 0.5f * std::sin(6.283f * f * t + ph);
    case 1: {
        const float x = f * t + ph - std::floor(f * t + ph);
        return 0.25f + std::exp(-std::pow((x - 0.1f) / 0.03f, 2.0f)) + 0.6f * std::exp(-std::pow((x - 0.24f) / 0.035f, 2.0f));
    }
    case 2: {
        const float n = organic::vnoise(t * 7.0f * f, ph * 13.0f, s);
        return 0.3f + 0.7f * n * n;
    }
    default: return 0.65f;
    }
}
/* an eye's gaze: held, then a quick jump elsewhere (a saccade) */
static juce::Point<float> gaze(int param, float t, float r)
{
    const uint32_t s = (uint32_t)param * 2246822519u + 3u;
    const float ph = (float)(s % 997u) * 0.01f, k = std::floor(t * 0.9f + ph);
    return {(organic::vnoise(k * 3.1f, ph, s) - 0.5f) * r * 0.16f, (organic::vnoise(k * 3.1f, ph + 7.0f, s) - 0.5f) * r * 0.16f};
}

/* light filaments: a thread of light tracing a shape's rim, never quite still */
static void filament(juce::Graphics &g, const juce::Path &p, float t, juce::Colour c, float w, uint32_t seed)
{
    juce::Path f;
    int i = 0;
    for (juce::PathFlatteningIterator it(p, {}, 1.0f); it.next(); ++i) {
        const float o = 1.6f * std::sin((float)i * 0.31f + t * (1.3f + 0.1f * (float)(seed % 7u))) + 1.0f * std::sin((float)i * 0.07f - t * 0.6f);
        const juce::Point<float> q(it.x2 + o * 0.6f, it.y2 + o);
        if (i == 0)
            f.startNewSubPath(q);
        else
            f.lineTo(q);
    }
    f.closeSubPath();
    g.setColour(c);
    g.strokePath(f, juce::PathStrokeType(w));
}

/* the params of a tab, for the picked instrument (-1: none) */
static std::array<int, 4> tabParams(int tab, int t)
{
    switch (tab) {
    case Panel::T_SOUND: return {tp(t, TP_K1), tp(t, TP_K2), tp(t, TP_K3), tp(t, TP_K4)};
    case Panel::T_ENGINE: return {tp(t, TP_FM), tp(t, TP_GRAIN), tp(t, TP_FILTER), tp(t, TP_CHAOS)};
    case Panel::T_EXCITE: return {tp(t, TP_TYPE), tp(t, TP_HARD), tp(t, TP_POS), tp(t, TP_BOUNCE)};
    case Panel::T_MOTION: return {tp(t, TP_RATE), tp(t, TP_DEPTH), tp(t, TP_SHAPE), tp(t, TP_TARGET)};
    case Panel::T_WEB: return {gp(G_TENSION), gp(G_DAMP), gp(G_REACH), gp(G_DRIFT)};
    case Panel::T_MASTER: return {gp(G_DRIVE), gp(G_SPACE), gp(G_PITCH), gp(G_GLITCH)};
    case Panel::T_MUTATE: return {gp(G_ERODE), gp(G_MORPH), gp(G_ENTANGLE), gp(G_RIPPLE)};
    case Panel::T_MIX: return {gp(G_WIDTH), gp(G_GLUE), gp(G_WEIGHT), gp(G_VOLUME)};
    default: return {gp(G_BPM), gp(G_SWING), -1, -1};
    }
}
static juce::String shortName(int p)
{
    if (p < NINST * NTP) {
        const int t = p / NTP, k = p % NTP;
        return k <= TP_K4 ? INST[t].knob[k].name : trackParamName(k);
    }
    return globalParamName(p - NINST * NTP);
}

Panel::Panel(CollapseProcessor &p) : proc(p)
{
    auto inset = [](const juce::Path &p, float k) {   /* (a window's water: a little inside its rim) */
        auto b = p.getBounds();
        juce::Path q(p);
        q.applyTransform(juce::AffineTransform::scale((b.getWidth() - 2 * k) / b.getWidth(), (b.getHeight() - 2 * k) / b.getHeight(),
                                                      b.getCentreX(), b.getCentreY()));
        return q;
    };
    lensD = std::make_unique<BioDisplay>(look->dispPath, 1.25f, 11u);
    tabsD = std::make_unique<BioDisplay>(inset(look->tabPath, 3.0f), 1.1f, 23u);
    patD = std::make_unique<BioDisplay>(inset(look->patPath, 3.0f), 1.1f, 37u);
    setOpaque(true);
    setWantsKeyboardFocus(false);
    startTimerHz(30);
}
Panel::~Panel() { stopTimer(); }

R Panel::sectionRect(int s)
{
    return skinSection(s);
    switch (s) {
    case S_LENS: return {10, 0, 640, 640};
    case S_POD: return POD.expanded(20, 20);
    default: return {30, 628, 1012, 252};      /* (the pads and the steps: the whole pod would barely grow) */
    }
}

/* -------------------------------------------------------------- layout --- */
std::vector<Panel::Knob> Panel::knobs() const
{
    std::vector<Knob> k;
    if (!studio) {                               /* the panel as the approved picture */
        skinKnobs(k);
        return k;
    }
    const int t = proc.picked.load();
    k.push_back({gp(G_MASS), MX, MY, MR - 8, 1, "MASS"});
    k.push_back({gp(G_CHAOS), CX, CY, CR - 6, 1, "CHAOS"});
    const char *side[3] = {"LEVEL", "LENGTH", "LINK"};
    const int sp[3] = {TP_LEVEL, TP_LEN, TP_LINK};
    for (int i = 0; i < 3; ++i)
        k.push_back({tp(t, sp[i]), POD.getRight() - 58, POD.getY() + 150 + (float)i * 100, 22, 1, side[i]});
    if (!studio) {
        auto ps = tabParams(tab, t);
        for (int i = 0; i < 4; ++i)
            if (ps[(size_t)i] >= 0)
                k.push_back({ps[(size_t)i], POD.getX() + 106 + (float)i * 140, POD.getY() + 222,
                             44.0f * (0.9f + 0.2f * (float)((ps[(size_t)i] * 7919) % 100) / 100.0f), 0, nullptr});
    } else {
        for (int c = 0; c < NTABS; ++c) {
            auto ps = tabParams(c, t);
            for (int r = 0; r < 4; ++r)
                if (ps[(size_t)r] >= 0)
                    k.push_back({ps[(size_t)r], POD.getX() + 66 + (float)c * 62, POD.getY() + 146 + (float)r * 70, 15,
                                 c >= T_WEB ? 1 : 0, nullptr});
        }
    }
    return k;
}

std::vector<Panel::Button> Panel::buttons() const
{
    std::vector<Button> b;
    if (!studio) {
        skinButtons(b);
        return b;
    }
    auto circ = [](float x, float y, float r) { return R(x - r, y - r, 2 * r, 2 * r); };
    b.push_back({B_PLAY, circ(TX, TY, 26), true});
    b.push_back({B_STOP, circ(TX, TY - 46, 16), true});
    b.push_back({B_PREV, circ(TX - 46, TY, 16), true});
    b.push_back({B_NEXT, circ(TX + 46, TY, 16), true});
    b.push_back({B_PERFORM, circ(TX, TY + 46, 16), true});
    const float tw = (POD.getWidth() - 80) / NTABS;
    for (int i = 0; i < NTABS; ++i)
        b.push_back({B_TAB0 + i, R(POD.getX() + 40 + tw * (float)i, POD.getY() + 24, tw, 46), false});
    for (int i = 0; i < NINST; ++i) {
        b.push_back({B_INST0 + i, circ(SEQ.getX() + 80 + (float)i * 118, SEQ.getY() + 66, 36), true});
        b.push_back({B_MUTE0 + i, R(SEQ.getX() + 64 + (float)i * 118, SEQ.getY() + 106, 32, 16), false});
    }
    for (int i = 0; i < 16; ++i)
        b.push_back({B_STEP0 + i, R(SEQ.getX() + 46 + (float)i * 62.0f, SEQ.getY() + 139, 54, 34), false});
    if (!proc.perform.load())
        for (int i = 0; i < 4; ++i)
            b.push_back({B_PAGE0 + i, R(SEQ.getRight() - 340 + (float)i * 72, SEQ.getY() + 139, 62, 34), false});
    else
        for (int i = 0; i < 5; ++i)
            b.push_back({B_XPAD0 + i, R(SEQ.getRight() - 340 + (float)i * 58, SEQ.getY() + 139, 52, 34), false});
    const R pw(SEQ.getRight() - 400, SEQ.getY() + 26, 360, 82);
    b.push_back({B_PATNAME, R(pw.getX() + 30, pw.getY() + 6, 300, 44), false});
    for (int i = 0; i < 5; ++i) {
        static const int B[5] = {B_SAVE, B_LOAD, B_RESET, B_UNDO, B_REDO};
        b.push_back({B[i], R(pw.getX() + PILL_X + (float)i * PILL_DX, pw.getY() + 48, PILL_W, 24), false});
    }
    b.push_back({B_STUDIO, R(SEQ.getX() + 548, SEQ.getY() + 191, 64, 28), false});
    b.push_back({B_ZLENS, R(LX - 70, LY - LCD_R - 14, 160, 20), false});
    b.push_back({B_ZPOD, R(POD.getX() + 40, POD.getY() + 84, 420, 26), false});
    b.push_back({B_ZSEQ, R(SEQ.getX() + 60, SEQ.getY() + 192, 200, 26), false});
    return b;
}

juce::AffineTransform Panel::toScreen() const
{
    const float s = (float)getWidth() / W;
    auto t = juce::AffineTransform::scale(s);
    if (zoom >= 0 && zoomT > 0.0f) {
        const R r = sectionRect(zoom);
        const float z = juce::jmin(W / r.getWidth(), H / r.getHeight());
        const float zz = 1.0f + (z - 1.0f) * zoomT;
        const P c = r.getCentre() + (P(W * 0.5f, H * 0.5f) - r.getCentre()) * (1.0f - zoomT);
        t = juce::AffineTransform::translation(-c.x, -c.y).scaled(zz).translated(W * 0.5f, H * 0.5f).scaled(s);
    }
    return t;
}
P Panel::toUnits(P px) const
{
    auto inv = toScreen().inverted();
    inv.transformPoint(px.x, px.y);
    return px;
}

int Panel::knobAt(P u) const
{
    auto k = knobs();
    for (int i = (int)k.size() - 1; i >= 0; --i)
        if (u.getDistanceFrom({k[(size_t)i].cx, k[(size_t)i].cy}) <= k[(size_t)i].r + 6)
            return i;
    return -1;
}
int Panel::buttonAt(P u) const
{
    for (const auto &b : buttons()) {
        if (b.round ? u.getDistanceFrom(b.r.getCentre()) <= b.r.getWidth() * 0.5f : b.r.contains(u))
            return b.id;
    }
    return B_NONE;
}

/* --------------------------------------------------------------- paint --- */
void Panel::resized()
{
    resizedAt = juce::Time::getMillisecondCounter();   /* (while it moves: the pictures stretched, made anew at rest) */
    repaint();
}

void Panel::text(juce::Graphics &g, const juce::String &t, R r, float size, juce::Colour c, juce::Justification j, bool bold)
{
    auto f = look->font(size, bold);
    float sz = size;
    while (sz > size * 0.8f && juce::GlyphArrangement::getStringWidth(f, t) > r.getWidth()) {   /* squeeze, never cut */
        sz -= 0.5f;
        f = look->font(sz, bold);
    }
    g.setFont(f);
    g.setColour(c);
    g.drawFittedText(t, r.toNearestInt(), j, 1, 0.8f);
}

void Panel::paint(juce::Graphics &g)
{
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float s = (float)getWidth() / W;
    float z = 1.0f;
    if (zoom >= 0) {
        const R r = sectionRect(zoom);
        z = juce::jmin(W / r.getWidth(), H / r.getHeight());
    }
    const float want = std::ceil(s * phys * z * 4.0f) / 4.0f;
    const bool moving = juce::Time::getMillisecondCounter() - resizedAt < 350u;
    if (bg.isNull() || (std::abs(want - bgMade) > 0.01f && !moving)) {
        bg = look->renderBackground(juce::jlimit(0.25f, 4.0f, want));
        bgMade = juce::jlimit(0.25f, 4.0f, want);
    }
    if (std::abs(partsMade - bgMade) > 0.001f) {
        parts.clear();
        partsMade = bgMade;
    }
    g.fillAll(juce::Colours::black);
    if (!studio) {
        {
            juce::Graphics::ScopedSaveState st(g);
            g.addTransform(toScreen());
            paintSkin(g);
        }
        paintZoomOverlay(g);
        return;
    }
    g.drawImageTransformed(bg, juce::AffineTransform::scale(1.0f / bgMade).followedBy(toScreen()));
    {
        juce::Graphics::ScopedSaveState st(g);
        g.addTransform(toScreen());
        drawDynamic(g);
    }
    {   /* the glow: what shines, drawn small, blurred twice (a tight halo and a wide bloom), laid over */
        const int gw = juce::jmax(8, getWidth() / 4), gh = juce::jmax(8, getHeight() / 4);
        juce::Image near(juce::Image::ARGB, gw, gh, true);
        {
            juce::Graphics gg(near);
            gg.addTransform(toScreen().scaled(0.25f));
            drawGlow(gg);
        }
        juce::Image wide = near.createCopy();
        organic::blur(near, 2);
        organic::blur(wide, 7);
        g.setOpacity(1.0f);
        g.drawImageTransformed(wide, juce::AffineTransform::scale(4.0f));
        g.drawImageTransformed(near, juce::AffineTransform::scale(4.0f));
    }
    paintZoomOverlay(g);
}

void Panel::paintZoomOverlay(juce::Graphics &g)
{
    {
        juce::Graphics::ScopedSaveState st(g);
        g.addTransform(toScreen());
        if (zoom >= 0) {                         /* the rest dimmed */
            juce::Path out;
            out.addRectangle(-2000.0f, -2000.0f, 6000.0f, 6000.0f);
            out.addRoundedRectangle(sectionRect(zoom), 24.0f);
            out.setUsingNonZeroWinding(false);
            g.setColour(juce::Colours::black.withAlpha(0.78f * zoomT));
            g.fillPath(out);
        }
    }
    if (zoom >= 0) {                             /* the way back: an X */
        const float d = 34.0f;
        R x(14, 14, d, d);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.fillEllipse(x);
        g.setColour(col::teal);
        g.drawEllipse(x, 1.5f);
        g.drawLine(x.getX() + 11, x.getY() + 11, x.getRight() - 11, x.getBottom() - 11, 2.0f);
        g.drawLine(x.getRight() - 11, x.getY() + 11, x.getX() + 11, x.getBottom() - 11, 2.0f);
    }
}

void Panel::drawNeural(juce::Graphics &g)
{
    if (neural.empty()) {                        /* grown once: a trunk from below, branching up into a dense crown */
        uint32_t s = 0x6e7572u;
        auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
        std::function<void(float, float, float, float, int)> grow = [&](float x, float y, float a, float len, int d) {
            const float x2 = x + std::cos(a) * len, y2 = y + std::sin(a) * len;
            neural.push_back({x, y, x2, y2, (float)d});
            if (d >= 7)
                return;
            const int kids = d < 2 ? 2 : 2 + (rnd() < 0.4f ? 1 : 0);
            for (int k = 0; k < kids; ++k)
                grow(x2, y2, a + (rnd() - 0.5f) * 1.5f, len * (0.68f + 0.15f * rnd()), d + 1);
        };
        grow(LX, LY + 78, -1.5708f, 34.0f, 0);
        for (int k = 0; k < 90; ++k) {           /* the crown's own web: short links between near points */
            const float a = rnd() * 6.283f, r = 58.0f * std::sqrt(rnd()), b = rnd() * 6.283f;
            const float x = LX + std::cos(a) * r, y = LY - 8 + std::sin(a) * r * 0.85f;
            neural.push_back({x, y, x + std::cos(b) * 14.0f, y + std::sin(b) * 14.0f, 8.0f});
        }
    }
    g.saveState();
    g.reduceClipRegion(look->dispPath);
    {   /* the glass chamber lit green from inside, brightest round the crown */
        juce::ColourGradient gl(col::teal.withAlpha(0.30f), LX, LY - 10, col::teal.withAlpha(0.0f), LX, LY - 10 + LCD_R, true);
        gl.addColour(0.55, juce::Colour(0xff1d7a0c).withAlpha(0.16f));
        g.setGradientFill(gl);
        g.fillPath(look->dispPath);
    }
    const float beat = 0.5f + 0.5f * std::sin(tsec * 2.0f);
    for (const auto &n : neural) {
        const float wave = 0.5f + 0.5f * std::sin(tsec * 3.0f - n.d * 0.9f);   /* light climbing the tree */
        const float w = n.d >= 8.0f ? 0.7f : juce::jmax(0.6f, 3.2f - n.d * 0.42f);
        g.setColour(col::teal.withAlpha(0.10f + 0.12f * wave));
        g.drawLine(n.x1, n.y1, n.x2, n.y2, w * 2.6f);
        g.setColour(col::ink.withAlpha(0.35f + 0.45f * wave * (n.d >= 8.0f ? 0.6f : 1.0f)));
        g.drawLine(n.x1, n.y1, n.x2, n.y2, w);
        if (n.d >= 6.0f && n.d < 8.0f) {         /* the synapses: points that flare */
            const float f = 0.3f + 0.7f * std::pow(0.5f + 0.5f * std::sin(tsec * 1.7f + n.x2 * 0.31f + n.y2 * 0.17f), 4.0f);
            g.setColour(juce::Colour(0xffe8ffc0).withAlpha(0.55f * f));
            g.fillEllipse(n.x2 - 1.6f, n.y2 - 1.6f, 3.2f, 3.2f);
        }
    }
    for (int k = 0; k < 60; ++k) {               /* motes drifting up through the acid */
        const float sp = 6.0f + (float)(k % 7) * 3.0f, ph = (float)k * 37.1f;
        const float y = LY + LCD_R - std::fmod(tsec * sp + ph * 3.0f, LCD_R * 2.0f);
        const float x = LX + std::sin(ph) * LCD_R * 0.85f + 6.0f * std::sin(tsec * 0.7f + ph);
        g.setColour(col::ink.withAlpha(0.18f + 0.3f * beat * (float)((k * 13) % 5) / 5.0f));
        g.fillEllipse(x - 1.0f, y - 1.0f, 2.0f, 2.0f);
    }
    g.restoreState();
}

void Panel::drawDrips(juce::Graphics &g)
{
    if (drips.empty()) {                         /* where it drips: under the lower edges of the metal, where there is room */
        const juce::Path *shapes[] = {&look->seqPath, &look->podPath, &look->lensBody, &look->clusterPath, &look->armPath};
        auto inside = [&](float x, float y) {
            for (auto *p : shapes)
                if (p->contains(x, y))
                    return true;
            return false;
        };
        uint32_t s = 0x5eed1234u;
        auto rnd = [&s] { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
        for (auto *p : shapes) {
            const R b = p->getBounds();
            for (float x = b.getX() + 18.0f; x < b.getRight() - 18.0f; x += 24.0f + 40.0f * rnd()) {
                if (rnd() < 0.45f)
                    continue;
                float y = -1.0f;
                for (float yy = b.getBottom(); yy > b.getY(); yy -= 0.5f)
                    if (p->contains(x, yy)) { y = yy; break; }
                if (y < 0.0f)
                    continue;
                float fr = 0.0f;
                while (fr < 120.0f && y + fr + 1.0f < H && !inside(x, y + fr + 1.0f))
                    fr += 1.0f;
                if (y + fr + 1.0f >= H)
                    fr = 120.0f;                 /* (off the bottom: it falls out of sight) */
                if (fr < 16.0f)
                    continue;
                Drip d;
                d.x = x, d.y = y - 0.5f, d.free = fr;
                d.w = 3.6f + 3.2f * rnd();
                d.len = juce::jmin(fr * 0.5f, 5.0f + 12.0f * rnd());
                d.period = 4.0f + 9.0f * rnd();
                d.ph = rnd();
                drips.push_back(d);
            }
        }
    }
    const juce::Colour dark(0xff0b3a05), mid(0xff4cc414), lite(0xffe4ffb0);   /* (acid: fluorescent, translucent) */
    for (const auto &d : drips) {
        const float ph = std::fmod(tsec / d.period + d.ph, 1.0f);
        const float grow = ph < 0.74f ? 1.0f - std::pow(1.0f - ph / 0.74f, 2.2f) : 1.0f;
        const float pinch = juce::jlimit(0.0f, 1.0f, (ph - 0.70f) / 0.08f);          /* the neck thins, then lets go */
        const float back = juce::jlimit(0.0f, 1.0f, (ph - 0.78f) / 0.16f);           /* what stays creeps back up */
        const float sway = 0.5f * std::sin(tsec * 0.9f + d.ph * 20.0f);
        const float L = d.len * (0.22f + 0.78f * grow) * (1.0f - 0.7f * back * back * (3.0f - 2.0f * back));
        const float rb = d.w * (0.6f + 0.7f * grow) * (ph < 0.78f ? 1.0f : 0.55f + 0.45f * (1.0f - back));
        const float top = d.w * 1.7f, neck = d.w * 0.62f * (1.0f - 0.8f * pinch) + 0.2f;
        juce::ColourGradient gr(dark, d.x - top, 0.0f, dark, d.x + top, 0.0f, false);
        gr.addColour(0.32, mid);
        gr.addColour(0.42, lite);
        gr.addColour(0.62, mid);
        const float bx = d.x + sway, by = d.y + L;
        juce::Path p;                            /* the hanging part: a meniscus at the edge, a neck, the bulb */
        p.startNewSubPath(d.x - top, d.y - 1.5f);
        p.cubicTo(d.x - top * 0.35f, d.y - 0.5f, d.x - neck, d.y + L * 0.25f, bx - neck, by - rb * 0.6f);
        p.cubicTo(bx - rb * 1.05f, by - rb * 0.2f, bx - rb * 1.0f, by + rb * 0.95f, bx, by + rb * 1.05f);
        p.cubicTo(bx + rb * 1.0f, by + rb * 0.95f, bx + rb * 1.05f, by - rb * 0.2f, bx + neck, by - rb * 0.6f);
        p.cubicTo(d.x + neck, d.y + L * 0.25f, d.x + top * 0.35f, d.y - 0.5f, d.x + top, d.y - 1.5f);
        p.closeSubPath();
        g.setGradientFill(gr);
        g.fillPath(p);
        g.setColour(lite.withAlpha(0.55f));      /* the lamp in it */
        g.fillEllipse(bx - rb * 0.45f, by - rb * 0.15f, rb * 0.42f, rb * 0.55f);
        g.setColour(col::teal.withAlpha(0.10f + 0.08f * grow));   /* (a little of the green inside, through it) */
        g.fillEllipse(bx - rb * 0.6f, by + rb * 0.1f, rb * 1.2f, rb * 0.8f);
        if (ph >= 0.78f) {                       /* the drop: falls, stretched by its speed, gone before it lands */
            const float tf = (ph - 0.78f) * d.period, fall = 0.5f * 700.0f * tf * tf;
            const float r0 = d.w * 1.05f, sp = juce::jmin(1.6f, 1.0f + tf * 2.0f);
            const float y = d.y + d.len + fall, fade = juce::jlimit(0.0f, 1.0f, (d.free - (y - d.y) - r0) / 8.0f);
            if (fade > 0.0f && y < H + 10.0f) {
                juce::ColourGradient dg(dark.withAlpha(fade), bx - r0, 0.0f, dark.withAlpha(fade), bx + r0, 0.0f, false);
                dg.addColour(0.4, lite.withAlpha(fade));
                dg.addColour(0.65, mid.withAlpha(fade));
                g.setGradientFill(dg);
                juce::Path dp;                   /* a falling drop: round below, pointed above */
                dp.startNewSubPath(bx, y - r0 * sp * 1.6f);
                dp.cubicTo(bx + r0 * 0.3f, y - r0 * sp * 0.9f, bx + r0, y - r0 * 0.3f, bx + r0, y + r0 * 0.2f);
                dp.cubicTo(bx + r0, y + r0 * 1.05f, bx - r0, y + r0 * 1.05f, bx - r0, y + r0 * 0.2f);
                dp.cubicTo(bx - r0, y - r0 * 0.3f, bx - r0 * 0.3f, y - r0 * sp * 0.9f, bx, y - r0 * sp * 1.6f);
                g.fillPath(dp);
                g.setColour(lite.withAlpha(0.5f * fade));
                g.fillEllipse(bx - r0 * 0.45f, y - r0 * 0.2f, r0 * 0.4f, r0 * 0.5f);
            }
        }
    }
}

void Panel::drawDynamic(juce::Graphics &g)
{
    drawDrips(g);
    /* the veins: light running along them, brighter when the web moves */
    {
        const float e = juce::jlimit(0.0f, 1.0f, energySm);
        for (size_t i = 0; i < look->veins.size(); ++i) {
            juce::Path d;
            const float dash[2] = {10.0f + 30.0f * e, 46.0f};
            juce::PathStrokeType(2.4f).createDashedStroke(d, look->veins[i], dash, 2);
            juce::Path moved;
            /* (the dashes move: drawn twice, shifted along by the phase, faded in and out) */
            const float a = 0.25f + 0.6f * e;
            g.setColour(col::teal.withAlpha(a * 0.35f));
            g.strokePath(look->veins[i], juce::PathStrokeType(4.0f));
            g.setColour((i == 2 ? col::amber : col::teal).withAlpha(a * (0.5f + 0.5f * std::sin(phase * 2.0f + (float)i))));
            g.fillPath(d);
        }
    }
    for (size_t i = 0; i < look->veinTree.size(); ++i) {
        const auto &[v, wd] = look->veinTree[i];
        const float run = std::sin(tsec * 2.2f - (float)i * 0.35f) * 0.5f + 0.5f;
        g.setColour(col::ink.withAlpha(0.15f + 0.5f * run * run));
        g.strokePath(v, juce::PathStrokeType(wd * 0.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    drawTransport(g);
    lensD->update(partsMade, tsec, [this](juce::Graphics &gg) { drawLens(gg); });
    lensD->draw(g);
    drawNeural(g);                               /* the living chamber: acid light, a neural tree, drifting motes */
    drawLens(g);                                 /* (names and nodes crisp on top) */
    text(g, "SPRING WEB", R(LX - 70, LY - LCD_R - 12, 160, 16), 12,
         swtd::HelpSettings::zoom() ? col::teal : col::label.withAlpha(0.8f));
    drawPod(g);
    drawSeq(g);
    for (const auto &k : knobs())
        drawKnob(g, k);
}

void Panel::drawTransport(juce::Graphics &g)
{
    auto chromeKey = [&](P c, float r, bool lit, juce::Colour lc) {
        drawPod(g, 900 + juce::roundToInt(c.x * 3 + c.y), R(c.x - r, c.y - r, 2 * r, 2 * r), juce::Colour(0xff8fb8b4), lc,
                lit ? 1.0f : 0.12f);
    };
    const bool play = proc.playing.load(), perf = proc.perform.load();
    chromeKey({TX, TY}, 26, play, col::teal);
    chromeKey({TX, TY - 46}, 16, false, col::teal);
    chromeKey({TX - 46, TY}, 16, false, col::teal);
    chromeKey({TX + 46, TY}, 16, false, col::teal);
    chromeKey({TX, TY + 46}, 16, perf, col::amber);
    const auto ink = juce::Colour(0xffcfe8e4).withAlpha(0.85f);
    g.setColour(play ? col::teal : ink);
    juce::Path tri;
    tri.addTriangle(TX - 7, TY - 11, TX - 7, TY + 11, TX + 12, TY);
    g.fillPath(tri);
    g.setColour(ink);
    g.fillRect(TX - 5, TY - 51, 10.0f, 10.0f);
    juce::Path pv, nx;
    pv.addTriangle(TX - 40, TY - 6, TX - 40, TY + 6, TX - 51, TY);
    nx.addTriangle(TX + 40, TY - 6, TX + 40, TY + 6, TX + 51, TY);
    g.fillPath(pv);
    g.fillPath(nx);
    g.setColour(perf ? col::amber : ink);
    g.fillEllipse(TX - 5, TY + 41, 10, 10);
    text(g, "PERFORM", R(TX - 60, TY + 64, 120, 14), 11, perf ? col::amber : col::label);
    text(g, "PATTERN", R(TX - 60, TY - 82, 120, 14), 11, col::label);
}

void Panel::drawLens(juce::Graphics &g)
{
    /* the hologram: radar rings, a slow sweep, the web of eight masses (pushed where the web has pushed them) */
    juce::Graphics::ScopedSaveState st(g);
    g.reduceClipRegion(look->dispPath);
    for (int i = 1; i <= 4; ++i) {
        const float r = LCD_R * 0.23f * (float)i;
        g.setColour(col::teal.withAlpha(0.08f + 0.02f * (float)i));
        g.drawEllipse(LX - r, LY - r * 0.82f, 2 * r, 2 * r * 0.82f, 1.0f);
    }
    {
        const float a = phase * 0.6f;
        juce::Path sw;
        sw.addPieSegment(LX - LCD_R, LY - LCD_R, LCD_R * 2, LCD_R * 2, a, a + 0.5f, 0.0f);
        juce::ColourGradient gr(col::teal.withAlpha(0.12f), LX, LY, col::teal.withAlpha(0.0f),
                                LX + LCD_R * std::sin(a), LY - LCD_R * std::cos(a), false);
        g.setGradientFill(gr);
        g.fillPath(sw);
    }
    const int topo = eng_topology(juce::roundToInt(proc.value(gp(G_CHAOS))));
    const int picked = proc.picked.load();
    P n[NINST];
    for (int t = 0; t < NINST; ++t) {
        const float a = (float)t / NINST * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
        const float rr = 102.0f + 8.0f * std::sin((float)t * 2.3f);
        n[t] = {LX + rr * std::cos(a) + proc.disp[t][0].load() * 0.9f, LY - 8 + rr * 0.66f * std::sin(a) + proc.disp[t][1].load() * 0.7f};
    }
    auto tied = [topo](int i, int j) {
        if (topo == 3)
            return true;
        if (topo == 2)
            return i == 0 || j == 0;
        if (std::abs(i - j) == 1)
            return true;
        return topo == 1 && ((i == 0 && (j == 7 || j == 5)) || (j == 0 && (i == 7 || i == 5)));
    };
    for (int i = 0; i < NINST; ++i)
        for (int j = i + 1; j < NINST; ++j)
            if (tied(i, j)) {
                const float e = juce::jlimit(0.0f, 1.0f, proc.energy[i].load() + proc.energy[j].load());
                g.setColour(col::teal.withAlpha(0.18f + 0.5f * e));
                juce::Path l;
                l.startNewSubPath(n[i]);
                /* a spring: a little zigzag along the tie */
                const P d = n[j] - n[i];
                const float len = d.getDistanceFromOrigin();
                const P u = d / juce::jmax(1.0f, len), v(-u.y, u.x);
                const int zz = 10;
                for (int k = 1; k < zz; ++k)
                    l.lineTo(n[i] + d * ((float)k / zz) + v * ((k & 1) ? 3.5f : -3.5f) * (0.5f + e));
                l.lineTo(n[j]);
                g.strokePath(l, juce::PathStrokeType(1.1f));
            }
    for (int t = 0; t < NINST; ++t) {
        const float e = juce::jlimit(0.0f, 1.0f, proc.env[t].load() * 1.6f);
        const auto c = instColour(t).interpolatedWith(col::ink, 0.4f);
        const float r = 6.0f + 6.0f * e;
        g.setColour(c.withAlpha(0.25f + 0.5f * e));
        g.fillEllipse(n[t].x - r * 2, n[t].y - r * 2, r * 4, r * 4);
        g.setColour(c.brighter(e));
        g.fillEllipse(n[t].x - r, n[t].y - r, 2 * r, 2 * r);
        if (t == picked) {
            g.setColour(col::amber);
            g.drawEllipse(n[t].x - 15, n[t].y - 15, 30, 30, 2.0f);
        }
        text(g, INST[t].tag, R(n[t].x - 30, n[t].y + 10, 60, 14), 12, col::ink.withAlpha(0.8f));
    }
    /* the words: the pattern, the clock, the knob last moved (its sweetspot big, as the FM-1 shows it) */
    const int slot = proc.getCurrentProgram();
    text(g, juce::String(slot + 1).paddedLeft('0', 2) + "  " + proc.slotName(slot), R(LX - 120, LY - 142, 250, 28), 22,
         col::ink);
    const bool host = proc.hostPlaying.load();
    juce::String clock = juce::String(juce::roundToInt(proc.bpmNow.load())) + " BPM  ";
    clock += host ? (!proc.hostArmed() ? "HOST  STOPPED" : proc.hostWait.load() ? "HOST  > IN" : "HOST") : proc.playing.load() ? "PLAYING" : "STOPPED";
    if (proc.nextPending.load())
        clock += "  > NEXT";
    text(g, clock, R(LX - 110, LY - 114, 230, 20), 14, col::ink.withAlpha(0.85f));
    juce::String big, small;
    if (lastTouched >= 0 && juce::Time::getMillisecondCounter() - touchedAt < 2500) {
        big = valueText(lastTouched, proc.value(lastTouched));
        small = (lastTouched < NINST * NTP ? juce::String(INST[lastTouched / NTP].name) + " " : juce::String()) + shortName(lastTouched);
    } else {
        big = valueText(gp(G_MASS), proc.value(gp(G_MASS))) + " " + DOT + " " + valueText(gp(G_CHAOS), proc.value(gp(G_CHAOS)));
        small = "MASS " + DOT + " CHAOS";
    }
    text(g, big, R(LX - 125, LY + 96, 260, 32), 26, col::ink);
    text(g, small, R(LX - 100, LY + 124, 210, 20), 13, col::ink.withAlpha(0.8f));

}

void Panel::drawKnob(juce::Graphics &g, const Knob &k)
{
    const float v01 = proc.param(k.param)->getValue();
    const float a0 = -2.36f, a1 = 2.36f, a = a0 + (a1 - a0) * v01;
    const P c(k.cx, k.cy);
    const float r = k.r;
    const uint32_t seed = (uint32_t)k.param * 2654435761u;
    const float jit = (float)((seed >> 8) & 255u) / 255.0f - 0.5f;   /* no two alike: the highlight, the tint */
    /* the value: a ring of light round it */
    {
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, r + 7, r + 7, 0.0f, a0, a, true);
        const bool hot = k.param >= gp(G_ERODE) && k.param <= gp(G_RIPPLE);
        int mode;
        float orb;
        const float pl = juce::jlimit(0.0f, 1.0f, pulse(k.param, tsec, mode, orb));
        const auto lc = (hot ? col::amber : col::teal).withMultipliedAlpha(0.45f + 0.55f * pl);
        if (mode == 3) {                         /* a light circling it */
            const P o(c.x + std::sin(orb) * (r + 7), c.y - std::cos(orb) * (r + 7));
            g.setColour(lc.withAlpha(0.9f));
            g.fillEllipse(o.x - 2.5f, o.y - 2.5f, 5.0f, 5.0f);
        }
        g.setColour(lc.withMultipliedAlpha(0.25f));
        g.strokePath(arc, juce::PathStrokeType(r > 30 ? 8.0f : 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(lc);
        g.strokePath(arc, juce::PathStrokeType(r > 30 ? 3.0f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path track;
        track.addCentredArc(c.x, c.y, r + 7, r + 7, 0.0f, a, a1, true);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.strokePath(track, juce::PathStrokeType(r > 30 ? 3.0f : 2.0f));
    }
    {
        const juce::Image &im = knobImage(k.param, r, k.style);
        const float m = organic::knobMargin(r);
        g.setOpacity(1.0f);   /* (an image takes the last colour's alpha: the part must not be see-through) */
        g.drawImageTransformed(im, juce::AffineTransform::scale(1.0f / partsMade).translated(c.x - r - m, c.y - r - m));
    }
    juce::ignoreUnused(jit);
    if (k.style == 0) {                          /* a pod: its groove at the value, wet */
        const float d = r * 0.9f;
        const juce::Line<float> ln(c.x + std::sin(a) * d * 0.3f, c.y - std::cos(a) * d * 0.3f, c.x + std::sin(a) * d * 0.88f,
                                   c.y - std::cos(a) * d * 0.88f);
        g.setColour(juce::Colour(0xff030506).withAlpha(0.9f));
        g.drawLine(ln, juce::jmax(3.0f, r * 0.1f));
        int mode;
        float orb;
        const float pl = juce::jlimit(0.0f, 1.0f, pulse(k.param, tsec, mode, orb));
        g.setColour(col::ink.withAlpha(0.35f + 0.65f * pl));   /* a slit of light in the furrow, breathing */
        g.drawLine(ln, juce::jmax(1.2f, r * 0.035f));
    } else {                                     /* an eye: its pupil looks at the value, and about */
        int mode;
        float orb;
        const float pl = juce::jlimit(0.0f, 1.0f, pulse(k.param, tsec, mode, orb));
        juce::ColourGradient iris(col::teal.withAlpha(0.45f * pl), c.x, c.y, col::teal.withAlpha(0.0f), c.x + r * 0.45f, c.y, true);
        g.setGradientFill(iris);
        g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.45f, r * 0.9f, r * 0.9f);
        const P dot = P(c.x + std::sin(a) * r * 0.22f, c.y - std::cos(a) * r * 0.22f) + gaze(k.param, tsec, r);
        g.setColour(col::teal);
        g.fillEllipse(dot.x - r * 0.12f, dot.y - r * 0.12f, r * 0.24f, r * 0.24f);
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.fillEllipse(dot.x - r * 0.05f, dot.y - r * 0.05f, r * 0.1f, r * 0.1f);
    }
    /* its name (and on the pod's big knobs, its sweetspot in a pill below) */
    if (k.label != nullptr) {
        if (k.param == gp(G_MASS) || k.param == gp(G_CHAOS))
            text(g, k.label, R(c.x - 50, c.y + r * 0.58f - 7, 100, 14), r > 45 ? 13 : 10, col::ink);
        else
            text(g, k.label, R(c.x - 40, c.y + r + 10, 80, 14), 11, col::label);
    } else if (r > 30) {
        text(g, shortName(k.param), R(c.x - 66, c.y + r + 12, 132, 16), 13, col::label);
        juce::Path pill;
        const R pr(c.x - 60, c.y + r + 34, 120, 28);
        pill.addRoundedRectangle(pr, 14);
        Look::well(g, pill);
        text(g, valueText(k.param, proc.value(k.param)), pr.reduced(8, 2), 14, col::ink);
    } else {
        text(g, shortName(k.param), R(c.x - 34, c.y + r + 8, 68, 13), 10, col::label);
    }
}

void Panel::drawPod(juce::Graphics &g)
{
    const int t = proc.picked.load();
    auto tabsPic = [this](juce::Graphics &gg, bool words) {
        const float tw = (POD.getWidth() - 80) / NTABS;
        for (int i = 0; i < NTABS; ++i) {
            const R r(POD.getX() + 40 + tw * (float)i, POD.getY() + 24, tw, 46);
            if (!studio && i == tab) {
                juce::Path p;
                p.addRoundedRectangle(r.reduced(4, 8), 15);
                gg.setColour(col::teal.withAlpha(0.8f));
                gg.fillPath(p);
            }
            if (words)
                text(gg, TAB_NAME[i], r.reduced(2, 0), 13, !studio && i == tab ? juce::Colour(0xff021204) : col::ink.withAlpha(0.9f));
        }
    };
    tabsD->update(partsMade, tsec, [&](juce::Graphics &gg) { tabsPic(gg, false); });
    tabsD->draw(g);
    tabsPic(g, true);                                  /* (the names crisp over the living glass) */
    const auto ic = instColour(t);
    text(g, juce::String(INST[t].name) + "   " + INST_LINE[t], R(POD.getX() + 50, POD.getY() + 86, 470, 22), 13,
         swtd::HelpSettings::zoom() ? col::teal : col::label, juce::Justification::centredLeft);
    g.setColour(ic);
    g.fillEllipse(POD.getX() + 40, POD.getY() + 94, 6, 6);
    if (studio)
        for (int c = 0; c < NTABS; ++c)
            text(g, TAB_NAME[c], R(POD.getX() + 66 + (float)c * 62 - 31, POD.getY() + 106, 62, 12), 10,
                 c >= T_WEB ? col::amber.withAlpha(0.8f) : col::ink.withAlpha(0.8f));
    /* the output's lights along the pod's foot */
    float pk = 0.0f;
    for (int i = 0; i < NINST; ++i)
        pk = juce::jmax(pk, proc.env[i].load());
    const int lit = juce::roundToInt(juce::jlimit(0.0f, 1.0f, pk * 1.2f) * 22.0f);
    for (int i = 0; i < 22; ++i) {
        const R r(POD.getX() + 70 + (float)i * 24, POD.getBottom() - 34, 16, 12);
        g.setColour(i < lit ? (i > 18 ? col::red : i > 14 ? col::amber : col::teal) : juce::Colour(0xff10181a));
        g.fillRoundedRectangle(r, 3);
    }
}

void Panel::drawSeq(juce::Graphics &g)
{
    const int picked = proc.picked.load();
    const uint32_t mu = proc.mutes.load();
    for (int t = 0; t < NINST; ++t) {
        const P c(SEQ.getX() + 80 + (float)t * 118, SEQ.getY() + 66);
        const float e = juce::jlimit(0.0f, 1.0f, proc.env[t].load() * 1.8f), r = 34.0f;
        const auto ic = instColour(t);
        const bool muted = (mu >> t) & 1u;
        drawPod(g, 100 + t, R(c.x - r, c.y - r, 2 * r, 2 * r), ic.darker(2.2f), ic, muted ? 0.05f : 0.18f + 0.82f * e);
        if (t == picked) {
            g.setColour(col::amber);
            g.drawEllipse(c.x - r - 3, c.y - r - 3, 2 * r + 6, 2 * r + 6, 2.0f);
        }
        text(g, INST[t].name, R(c.x - 38, c.y - 5, 76, 14), 12, juce::Colours::black.withAlpha(0.8f));   /* (its shadow) */
        text(g, INST[t].name, R(c.x - 39, c.y - 7, 76, 14), 12, juce::Colours::white.withAlpha(muted ? 0.4f : 0.95f));
        const R m(c.x - 16, SEQ.getY() + 106, 32, 16);
        g.setColour(muted ? col::red : juce::Colour(0xff12191b));
        g.fillRoundedRectangle(m.reduced(6, 4), 3);
        text(g, "MUTE", m.translated(0, 9), 8.5f, col::labelDim);
    }
    /* the pattern window */
    const R pw(SEQ.getRight() - 400, SEQ.getY() + 26, 360, 82);
    const int slot = proc.getCurrentProgram();
    const bool edited = proc.slotEdited();
    auto patPic = [&](juce::Graphics &gg, bool crisp) {
        if (crisp)
        text(gg, "PATTERN " + juce::String(slot + 1).paddedLeft('0', 2) + "/" + juce::String(NPATTERNS) + "   "
                     + proc.slotName(slot) + (edited ? " *" : ""),
             R(pw.getX() + 24, pw.getY() + 8, 312, 26), 18, col::ink);
        for (int i = 0; i < 5; ++i) {
            static const char *const S[5] = {"SAVE", "LOAD", "RESET", "UNDO", "REDO"};
            const char *s = S[i];
            const bool off = (i == 3 && !proc.history.canUndo()) || (i == 4 && !proc.history.canRedo());
            const R b(pw.getX() + PILL_X + (float)i * PILL_DX, pw.getY() + 49, PILL_W, 22);
            if (crisp) {                         /* small dark glass pills */
                gg.setColour(juce::Colour(0xff031005).withAlpha(0.85f));
                gg.fillRoundedRectangle(b, 11.0f);
                gg.setColour(col::teal.withAlpha(0.45f));
                gg.drawRoundedRectangle(b, 11.0f, 1.0f);
            }
            if (crisp)
                text(gg, s, b, 13, col::teal.withAlpha(off ? 0.4f : 1.0f));
        }
    };
    patD->update(partsMade, tsec, [&](juce::Graphics &gg) { patPic(gg, false); });
    patD->draw(g);
    patPic(g, true);

    /* the steps (the picked track's page), or PERFORM's pads */
    const bool perf = proc.perform.load();
    const int page = proc.stepPage.load();
    const pattern_t pat = proc.slotCopy(slot);
    const int len = pat.tr[picked].len, now = proc.trackStep[picked].load();
    const uint32_t held = proc.padsHeld.load();
    static const char *const PADS_SHORT[NPADS] = {"COLLAPSE", "ZERO-G", "BLK HOLE", "FREEZE", "REWIND", "REP 1/8", "REP 1/16",
                                                  "REP 1/32", "TAPE", "SWEEP", "DRIFT", "AVALNCH", "UP", "DOWN", "BREAK",
                                                  "DROP", "GATE", "HALF", "LO-FI", "THROW", "STUTTER"};
    for (int i = 0; i < 16; ++i) {
        const R r(SEQ.getX() + 46 + (float)i * 62.0f, SEQ.getY() + 139, 54, 34);
        juce::Colour light = col::teal;
        float lit = 0.06f;
        if (perf) {
            light = col::amber;
            lit = (held >> i) & 1u ? 1.0f : 0.15f;
        } else {
            const int s = page * 16 + i;
            const int st = s < 64 ? (step_acc(&pat.tr[picked], s) ? 2 : step_on(&pat.tr[picked], s) ? 1 : 0) : 0;
            lit = s >= len ? 0.0f : st == 2 ? 1.0f : st == 1 ? 0.55f : 0.06f;
            if (now >= 0 && now == s)
                light = col::amber, lit = juce::jmax(lit, 0.8f);
        }
        drawPod(g, 200 + i, r, juce::Colour(0xff1f3a24), light, lit);
        if (perf)
            text(g, PADS_SHORT[i], r.reduced(3, 0), 9.5f, (held >> i) & 1u ? juce::Colours::black : col::amber);

        if (!perf && (i & 3) == 0) {           /* the beats: a dot under every fourth */
            g.setColour(col::labelDim);
            g.fillEllipse(r.getCentreX() - 2, r.getBottom() + 10, 4, 4);
        }
    }
    if (!perf) {
        for (int i = 0; i < 4; ++i) {
            const R r(SEQ.getRight() - 340 + (float)i * 72, SEQ.getY() + 139, 62, 34);
            const bool on = i == page, used = i * 16 < len;
            g.setColour(on ? col::teal : juce::Colour(0xff10171a));
            g.fillRoundedRectangle(r, 10);
            text(g, juce::String(i * 16 + 1) + "-" + juce::String(i * 16 + 16), r, 12,
                 on ? juce::Colour(0xff031011) : used ? col::ink : col::labelDim);
        }
        text(g, "LENGTH " + juce::String(len), R(SEQ.getRight() - 340, SEQ.getY() + 118, 280, 16), 11, col::label);
    } else {
        for (int i = 0; i < 5; ++i) {
            const R r(SEQ.getRight() - 340 + (float)i * 58, SEQ.getY() + 139, 52, 34);
            const bool on = (held >> (16 + i)) & 1u;
            g.setColour(on ? col::amber : juce::Colour(0xff2a1a0c));
            g.fillRoundedRectangle(r, 10);
            text(g, PADS_SHORT[16 + i], r.reduced(2, 0), 9.5f, on ? juce::Colours::black : col::amber);
        }
    }
    /* the foot: STUDIO (a living cell, lit when on, no words) and the maker's mark pressed into the metal */
    {
        const R r(SEQ.getX() + 548, SEQ.getY() + 191, 64, 28);
        drawPod(g, studio ? 9101 : 9100, r, studio ? col::amber : col::tealDim, col::amber, studio ? 0.5f : 0.0f);
        for (int k = 0; k < 9; ++k) {            /* nine cells: every page at once */
            const float a = (float)k * 2.39996f, d = 2.2f * std::sqrt((float)k + 0.5f);
            const float x = r.getCentreX() + std::cos(a) * d * 1.5f, y = r.getCentreY() + std::sin(a) * d;
            const float pu = 0.5f + 0.5f * std::sin(tsec * 2.1f + (float)k * 0.9f);
            g.setColour((studio ? col::amber : col::teal).withAlpha(studio ? 0.55f + 0.4f * pu : 0.18f + 0.12f * pu));
            g.fillEllipse(x - 1.7f, y - 1.7f, 3.4f, 3.4f);
        }
    }
    {
        const R r(SEQ.getRight() - 260, SEQ.getY() + 194, 180, 22);
        text(g, "SWTDR34MZ", r.translated(0.0f, 1.0f), 13, juce::Colour(0xff050806).withAlpha(0.75f), juce::Justification::centredRight);
        text(g, "SWTDR34MZ", r.translated(0.0f, -0.6f), 13, juce::Colour(0xffa7b5a2).withAlpha(0.22f), juce::Justification::centredRight);
        text(g, "SWTDR34MZ", r, 13, juce::Colour(0xff26302a), juce::Justification::centredRight);
    }
}

const juce::Image &Panel::knobImage(int param, float r, int style)
{
    const long key = (long)param * 8 + style + (long)(r * 10.0f) * 100000;
    auto it = parts.find(key);
    if (it == parts.end())
        it = parts.emplace(key, organic::knob(r, style, (uint32_t)param * 2654435761u + 77u, partsMade)).first;
    return it->second;
}

const juce::Image &Panel::podImage(int key, float w, float h, juce::Colour tint)
{
    const long k = -1 - (long)key;
    auto it = parts.find(k);
    if (it == parts.end())
        it = parts.emplace(k, organic::pod(w, h, (uint32_t)key * 40503u + 9u, partsMade, tint)).first;
    return it->second;
}

/* a membrane over a light: the light (lit 0..1) shows through its middle */
void Panel::drawPod(juce::Graphics &g, int key, R r, juce::Colour tint, juce::Colour light, float lit)
{
    if (lit > 0.01f) {
        juce::ColourGradient gl(light.withAlpha(juce::jlimit(0.0f, 1.0f, lit)), r.getCentreX(), r.getCentreY(),
                                light.withAlpha(0.0f), r.getCentreX() + r.getHeight() * 0.62f, r.getCentreY(), true);
        g.setGradientFill(gl);
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
    }
    const juce::Image &im = podImage(key, r.getWidth(), r.getHeight(), tint);
    g.drawImageTransformed(im, juce::AffineTransform::scale(1.0f / partsMade).translated(r.getX() - 6.0f, r.getY() - 6.0f));
}

void Panel::drawGlow(juce::Graphics &g)
{
    /* the vein trees: light pulsing out of the glass into the metal, along every branch */
    {
        const float e = juce::jlimit(0.0f, 1.0f, energySm);
        for (size_t i = 0; i < look->veinTree.size(); ++i) {
            const auto &[v, wd] = look->veinTree[i];
            const float run = std::sin(tsec * 2.2f - (float)i * 0.35f) * 0.5f + 0.5f;   /* (outward, branch by branch) */
            g.setColour(col::teal.withAlpha((0.25f + 0.55f * e) * (0.35f + 0.65f * run * run)));
            g.strokePath(v, juce::PathStrokeType(wd * 0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    lensD->drawLight(g);
    tabsD->drawLight(g);
    patD->drawLight(g);
    /* the veins */
    const float e = juce::jlimit(0.0f, 1.0f, energySm);
    for (size_t i = 0; i < look->veins.size(); ++i) {
        g.setColour((i == 2 ? col::amber : col::teal).withAlpha(0.35f + 0.5f * e));
        g.strokePath(look->veins[i], juce::PathStrokeType(3.0f));
    }
    /* the knobs' rings of light, the eyes' pupils */
    for (const auto &k : knobs()) {
        const float v01 = proc.param(k.param)->getValue(), a0 = -2.36f, a = a0 + 4.72f * v01;
        const bool hot = k.param >= gp(G_ERODE) && k.param <= gp(G_RIPPLE);
        juce::Path arc;
        arc.addCentredArc(k.cx, k.cy, k.r + 7, k.r + 7, 0.0f, a0, a, true);
        int mode;
        float orb;
        const float pl = juce::jlimit(0.0f, 1.0f, pulse(k.param, tsec, mode, orb));
        g.setColour((hot ? col::amber : col::teal).withAlpha(0.35f + 0.6f * pl));
        g.strokePath(arc, juce::PathStrokeType(k.r > 30 ? 5.0f : 3.5f));
        if (mode == 3) {
            g.setColour(col::ink);
            g.fillEllipse(k.cx + std::sin(orb) * (k.r + 7) - 5, k.cy - std::cos(orb) * (k.r + 7) - 5, 10, 10);
        }
        if (k.style == 0) {
            const float d = k.r * 0.9f;
            g.setColour(col::teal.withAlpha(0.3f + 0.7f * pl));
            g.drawLine(k.cx + std::sin(a) * d * 0.3f, k.cy - std::cos(a) * d * 0.3f, k.cx + std::sin(a) * d * 0.88f,
                       k.cy - std::cos(a) * d * 0.88f, k.r * 0.12f);
        }
        if (k.style == 1) {
            const P dot = P(k.cx + std::sin(a) * k.r * 0.22f, k.cy - std::cos(a) * k.r * 0.22f) + gaze(k.param, tsec, k.r);
            g.setColour(col::teal.withAlpha(0.4f + 0.6f * pl));
            g.fillEllipse(dot.x - k.r * 0.2f, dot.y - k.r * 0.2f, k.r * 0.4f, k.r * 0.4f);
        }
    }
    /* the pads, the steps, the transport: their lights */
    const int picked = proc.picked.load(), page = proc.stepPage.load(), slot = proc.getCurrentProgram();
    const uint32_t mu = proc.mutes.load(), held = proc.padsHeld.load();
    for (int t = 0; t < NINST; ++t) {
        const float lit = ((mu >> t) & 1u) ? 0.0f : juce::jlimit(0.0f, 1.0f, proc.env[t].load() * 1.8f);
        if (lit > 0.02f) {
            g.setColour(instColour(t).withAlpha(lit));
            g.fillEllipse(SEQ.getX() + 80 + (float)t * 118 - 30, SEQ.getY() + 36, 60, 60);
            juce::Path rim;
            rim.addEllipse(SEQ.getX() + 80 + (float)t * 118 - 38, SEQ.getY() + 28, 76, 76);
            filament(g, rim, tsec * 2.0f, col::ink.withAlpha(lit), 2.5f, (uint32_t)t);
        }
    }
    const bool perf = proc.perform.load();
    const pattern_t pat = proc.slotCopy(slot);
    const int len = pat.tr[picked].len, now = proc.trackStep[picked].load();
    for (int i = 0; i < 16; ++i) {
        const R r(SEQ.getX() + 46 + (float)i * 62.0f, SEQ.getY() + 139, 54, 34);
        const int s = page * 16 + i;
        float lit = 0.0f;
        juce::Colour c = col::teal;
        if (perf)
            lit = (held >> i) & 1u ? 1.0f : 0.0f, c = col::amber;
        else if (s < len) {
            lit = step_acc(&pat.tr[picked], s) ? 0.9f : step_on(&pat.tr[picked], s) ? 0.45f : 0.0f;
            if (now == s)
                lit = 1.0f, c = col::amber;
        }
        if (lit > 0.0f) {
            g.setColour(c.withAlpha(lit));
            g.fillRoundedRectangle(r.reduced(6, 6), 10);
        }
    }
    if (proc.playing.load()) {
        g.setColour(col::teal);
        g.fillEllipse(TX - 20, TY - 20, 40, 40);
    }
    if (perf) {
        g.setColour(col::amber);
        g.fillEllipse(TX - 10, TY + 36, 20, 20);
    }
    /* the hologram's masses, the pod's meter */
    for (int t = 0; t < NINST; ++t) {
        const float a = (float)t / NINST * juce::MathConstants<float>::twoPi - juce::MathConstants<float>::halfPi;
        const float rr = 102.0f + 8.0f * std::sin((float)t * 2.3f), en = juce::jlimit(0.0f, 1.0f, proc.env[t].load() * 1.6f);
        const P n(LX + rr * std::cos(a) + proc.disp[t][0].load() * 0.9f, LY - 8 + rr * 0.66f * std::sin(a) + proc.disp[t][1].load() * 0.7f);
        g.setColour(instColour(t).interpolatedWith(col::ink, 0.4f).withAlpha(0.4f + 0.6f * en));
        g.fillEllipse(n.x - 8 - 8 * en, n.y - 8 - 8 * en, 16 + 16 * en, 16 + 16 * en);
    }
    float pk = 0.0f;
    for (int i = 0; i < NINST; ++i)
        pk = juce::jmax(pk, proc.env[i].load());
    const int lit = juce::roundToInt(juce::jlimit(0.0f, 1.0f, pk * 1.2f) * 22.0f);
    for (int i = 0; i < lit; ++i) {
        g.setColour(i > 18 ? col::red : i > 14 ? col::amber : col::teal);
        g.fillRoundedRectangle(POD.getX() + 70 + (float)i * 24, POD.getBottom() - 34, 16, 12, 3);
    }
    if (!studio) {                               /* the tab chosen */
        const float tw = (POD.getWidth() - 80) / NTABS;
        g.setColour(col::teal.withAlpha(0.22f));
        g.fillRoundedRectangle(POD.getX() + 44 + tw * (float)tab, POD.getY() + 31, tw - 8, 32, 16);
    }
}

/* --------------------------------------------------------------- mouse --- */
void Panel::mouseMove(const juce::MouseEvent &e)
{
    const P u = toUnits(e.position);
    setMouseCursor(knobAt(u) >= 0 ? juce::MouseCursor::UpDownResizeCursor
                   : buttonAt(u) != B_NONE ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void Panel::mouseDown(const juce::MouseEvent &e)
{
    if (zoom >= 0 && e.position.x < 56 && e.position.y < 56) {
        zoom = -1;
        zoomT = 0.0f;
        repaint();
        return;
    }
    const P u = toUnits(e.position);
    const int k = knobAt(u);
    if (k >= 0) {
        const Knob kn = knobs()[(size_t)k];
        auto *prm = proc.param(kn.param);
        if (e.mods.isPopupMenu()) {              /* the host's menu (MIDI learn, automation) */
            if (auto *ed = findParentComponentOfClass<juce::AudioProcessorEditor>())
                if (auto *ctx = ed->getHostContext())
                    if (auto menu = ctx->getContextMenuForParameter(prm))
                        menu->showNativeMenu(ed->getMouseXYRelative());
            return;
        }
        dragKnob = kn.param;
        dragStart = e.position.y;
        dragValue = prm->getValue();
        swtd::gestureBegin(prm);
        lastTouched = kn.param;
        touchedAt = juce::Time::getMillisecondCounter();
        return;
    }
    const int b = buttonAt(u);
    if (zoom >= 0 && b == B_NONE && !sectionRect(zoom).contains(u)) {
        zoom = -1;
        zoomT = 0.0f;
        repaint();
        return;
    }
    press(b, e);
}

void Panel::mouseDrag(const juce::MouseEvent &e)
{
    if (nameDown && e.getDistanceFromDragStart() > 6) {
        nameDown = false;
        const auto f = proc.writeMidi(proc.getCurrentProgram());
        if (f.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles({f.getFullPathName()}, false, this);
        return;
    }
    if (dragKnob < 0)
        return;
    auto *prm = proc.param(dragKnob);
    const float range = e.mods.isShiftDown() ? 1200.0f : 260.0f;
    const float s = (float)getWidth() / W;
    float v = juce::jlimit(0.0f, 1.0f, dragValue + (dragStart - e.position.y) / (range * s));
    prm->setValueNotifyingHost(v);
    touchedAt = juce::Time::getMillisecondCounter();
    repaint();
}

void Panel::mouseUp(const juce::MouseEvent &)
{
    if (nameDown) {
        nameDown = false;
        patternMenu();
    }
    if (dragKnob >= 0)
        swtd::gestureEnd(proc.param(dragKnob));
    dragKnob = -1;
    if (held >= 0) {
        proc.padsHeld = proc.padsHeld.load() & ~(1u << held);
        held = -1;
    }
}

void Panel::mouseDoubleClick(const juce::MouseEvent &e)
{
    const int k = knobAt(toUnits(e.position));
    if (k < 0)
        return;
    auto *prm = proc.param(knobs()[(size_t)k].param);
    swtd::gestureBegin(prm);
    prm->setValueNotifyingHost(prm->getDefaultValue());
    swtd::gestureEnd(prm);
}

void Panel::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
    const int k = knobAt(toUnits(e.position));
    if (k < 0)
        return;
    auto *prm = proc.param(knobs()[(size_t)k].param);
    prm->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, prm->getValue() + w.deltaY * 0.05f));
    swtd::gestureTouch(this, prm);
    lastTouched = knobs()[(size_t)k].param;
    touchedAt = juce::Time::getMillisecondCounter();
}

void Panel::press(int b, const juce::MouseEvent &e)
{
    const int picked = proc.picked.load();
    const bool zoomOn = swtd::HelpSettings::zoom();
    const bool host = proc.hostPlaying.load();  /* (while the host plays: the pattern in on the next bar, or out) */
    if (b == B_PLAY && host)
        proc.setHostArm(!proc.hostArmed());
    else if (b == B_STOP && host)
        proc.setHostArm(false);
    else if (b == B_PLAY) {
        proc.setInternalPlay(!proc.internalPlaying());
        proc.setHostArm(true);
    } else if (b == B_STOP) {
        proc.setInternalPlay(false);
        proc.setHostArm(true);
    }
    else if (b == B_PREV || b == B_NEXT)
        proc.selectSlot((proc.getCurrentProgram() + (b == B_NEXT ? 1 : NPATTERNS - 1)) % NPATTERNS);
    else if (b == B_PERFORM)
        proc.perform = !proc.perform.load();
    else if (b >= B_TAB0 && b < B_TAB0 + NTABS) {
        tab = b - B_TAB0;
        studio = false;
    } else if (b >= B_INST0 && b < B_INST0 + NINST) {
        proc.picked = b - B_INST0;
        proc.hit(b - B_INST0, e.mods.isShiftDown() ? 0.68f : 1.0f);
    } else if (b >= B_MUTE0 && b < B_MUTE0 + NINST)
        proc.mutes = proc.mutes.load() ^ (1u << (b - B_MUTE0));
    else if (b >= B_STEP0 && b < B_STEP0 + 16) {
        const int i = b - B_STEP0;
        if (proc.perform.load()) {
            held = i;
            proc.padsHeld = proc.padsHeld.load() | (1u << i);
        } else {
            const int s = proc.stepPage.load() * 16 + i, st = proc.stepState(picked, s);
            /* click: on / off; right click (or alt): accent */
            const int next = e.mods.isPopupMenu() || e.mods.isAltDown() ? (st == 2 ? 1 : 2) : (st ? 0 : 1);
            proc.setStep(picked, s, next);
        }
    } else if (b >= B_PAGE0 && b < B_PAGE0 + 4)
        proc.stepPage = b - B_PAGE0;
    else if (b >= B_XPAD0 && b < B_XPAD0 + 5) {
        held = 16 + b - B_XPAD0;
        proc.padsHeld = proc.padsHeld.load() | (1u << held);
    } else if (b == B_PATNAME)
        nameDown = true;                         /* (a click: the list; a drag: the pattern out as MIDI) */
    else if (b == B_SAVE)
        saveDialog();
    else if (b == B_LOAD)
        loadDialog();
    else if (b == B_RESET)
        proc.resetSlot();
    else if (b == B_UNDO)
        proc.history.undo();
    else if (b == B_REDO)
        proc.history.redo();
    else if (b == B_STUDIO)
        studio = !studio;
    else if (zoomOn && (b == B_ZLENS || b == B_ZPOD || b == B_ZSEQ)) {
        const int s = b == B_ZLENS ? S_LENS : b == B_ZPOD ? S_POD : S_SEQ;
        zoom = zoom == s ? -1 : s;
        zoomT = zoom >= 0 ? 0.05f : 0.0f;
    }
    repaint();
}

void Panel::patternMenu()
{
    juce::PopupMenu m;
    for (int i = 0; i < NPATTERNS; ++i)
        m.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 2) + "  " + proc.slotName(i) + "   " + FACTORY[i].genre, true,
                  i == proc.getCurrentProgram());
    m.addSeparator();
    m.addItem(100, "Save pattern as file...");
    m.addItem(101, "Load pattern file...");
    m.addItem(104, "Save pattern as MIDI file...  (or drag the name out)");
    m.addItem(102, "Reset this slot to factory");
    m.addItem(103, "Open the patterns folder");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                    [sp = juce::Component::SafePointer<Panel>(this)](int r) {
                        if (sp == nullptr || r == 0)
                            return;
                        if (r <= NPATTERNS)
                            sp->proc.selectSlot(r - 1);
                        else if (r == 100)
                            sp->saveDialog();
                        else if (r == 101)
                            sp->loadDialog();
                        else if (r == 104)
                            sp->midiDialog();
                        else if (r == 102)
                            sp->proc.resetSlot();
                        else if (r == 103) {
                            CollapseProcessor::patternFolder().createDirectory();
                            CollapseProcessor::patternFolder().startAsProcess();
                        }
                    });
}

void Panel::saveDialog()
{
    CollapseProcessor::patternFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser>(
        "Save the pattern", CollapseProcessor::patternFolder().getChildFile(proc.slotName(proc.getCurrentProgram()) + ".collapse"),
        "*.collapse");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [sp = juce::Component::SafePointer<Panel>(this)](const juce::FileChooser &fc) {
                             if (sp != nullptr && fc.getResult() != juce::File())
                                 sp->proc.savePatternFile(fc.getResult().withFileExtension("collapse"));
                         });
}

void Panel::midiDialog()
{
    const auto src = proc.writeMidi(proc.getCurrentProgram());
    chooser = std::make_unique<juce::FileChooser>(
        "Save the pattern as MIDI", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(src.getFileName()), "*.mid");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [src](const juce::FileChooser &fc) {
                             if (fc.getResult() != juce::File())
                                 src.copyFileTo(fc.getResult().withFileExtension("mid"));
                         });
}

void Panel::loadDialog()
{
    CollapseProcessor::patternFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser>("Load a pattern", CollapseProcessor::patternFolder(), "*.collapse");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [sp = juce::Component::SafePointer<Panel>(this)](const juce::FileChooser &fc) {
                             if (sp != nullptr && fc.getResult().existsAsFile())
                                 sp->proc.loadPatternFile(fc.getResult());
                         });
}

void Panel::timerCallback()
{
    phase += 0.05f;
    tsec += 1.0f / 30.0f;
    float e = 0.0f;
    for (int t = 0; t < NINST; ++t)
        e += proc.energy[t].load();
    energySm += (e / 3.0f - energySm) * 0.2f;
    if (zoom >= 0 && zoomT < 1.0f)
        zoomT = juce::jmin(1.0f, zoomT + 0.2f);
    repaint();
}

swtd::Found Panel::find(juce::Point<int> p)
{
    const P u = toUnits(p.toFloat());
    swtd::Found f;
    const int k = knobAt(u);
    if (k >= 0) {
        const int prm = knobs()[(size_t)k].param;
        f.param = proc.param(prm);
        f.label = shortName(prm).toUpperCase();
        return f;
    }
    const int b = buttonAt(u);
    if (b == B_PLAY) f.label = "PLAY";
    else if (b == B_STOP) f.label = "STOP";
    else if (b == B_PREV || b == B_NEXT || b == B_PATNAME) f.label = "PATTERN";
    else if (b == B_PERFORM) f.label = "PERFORM";
    else if (b >= B_TAB0 && b < B_TAB0 + NTABS) f.label = TAB_NAME[b - B_TAB0];
    else if (b >= B_INST0 && b < B_INST0 + NINST) f.label = INST[b - B_INST0].name;
    else if (b >= B_MUTE0 && b < B_MUTE0 + NINST) f.label = "MUTE";
    else if (b >= B_STEP0 && b < B_STEP0 + 16) f.label = proc.perform.load() ? "PADS" : "STEPS";
    else if (b >= B_PAGE0 && b < B_PAGE0 + 4) f.label = "PAGES";
    else if (b >= B_XPAD0 && b < B_XPAD0 + 5) f.label = "PADS";
    else if (b == B_SAVE) f.label = "SAVE";
    else if (b == B_LOAD) f.label = "LOAD";
    else if (b == B_RESET) f.label = "RESET";
    else if (b == B_UNDO) f.label = "UNDO";
    else if (b == B_REDO) f.label = "REDO";
    else if (b == B_STUDIO) f.label = "SOUND";
    else if (b == B_ZLENS || b == B_ZPOD || b == B_ZSEQ) f.label = "ZOOM";
    return f;
}
#include "Skin.inc"
} // namespace cui
