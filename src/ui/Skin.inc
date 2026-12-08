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
        lensOut = juce::Image(juce::Image::ARGB, 448, 448, true);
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
        lut[i] = juce::jlimit(0.0f, 1.0f, 0.05f + 0.20f * w * w + 0.28f * heart * (0.4f + 0.6f * w));
    }
    {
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
    g.drawImage(sk.acidOut, R(0, 0, W, H), juce::RectanglePlacement::stretchToFit);
}

/* the lens: a liquid, never still; the brain floats in it */
void Panel::paintLensLiquid(juce::Graphics &g, Skin &sk)
{
    const int N = sk.lensOut.getWidth(), S = sk.lensN;
    const float t = tsec, k = (float)S / (float)N;
    const float bx = 0.02f, by = -0.074f;        /* the brain's centre (lens units -1..1) */
    const float fx = (std::sin(t * 0.47f) * 4.5f + std::sin(t * 0.83f) * 1.5f) * (float)S / 816.0f * 2.0f,
                fy = (std::cos(t * 0.36f) * 6.0f + std::sin(t * 0.71f) * 2.0f) * (float)S / 816.0f * 2.0f;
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
            sx += inside * (2.4f * std::sin(v * 9.0f + t * 1.1f) + 1.3f * std::sin((u + v) * 14.0f - t * 0.8f));
            sy += inside * (2.4f * std::cos(u * 8.0f - t * 0.9f) + 1.3f * std::cos((u - v) * 12.0f + t * 0.7f));
            /* the brain: carried by it */
            const float bd2 = std::sqrt((u - bx) * (u - bx) + (v - by) * (v - by));
            const float wb = juce::jlimit(0.0f, 1.0f, (0.66f - bd2) / 0.22f);
            sx -= wb * fx, sy -= wb * fy;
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
    const auto c = SP(397, 345);
    const float rw = 204.0f * KX, rh = 204.0f * KY;
    g.drawImage(sk.lensOut, R(c.x - rw, c.y - rh, 2 * rw, 2 * rh), juce::RectanglePlacement::stretchToFit);
    for (int i = 0; i < 40; ++i) {               /* fine motes rising through it */
        const float sp = 5.0f + (float)(i % 6) * 2.5f, ph = (float)i * 41.3f;
        const float yy = c.y + rh * 0.8f - std::fmod(t * sp + ph * 2.0f, rh * 1.6f);
        const float xx = c.x + std::sin(ph) * rw * 0.7f + 4.0f * std::sin(t * 0.6f + ph);
        g.setColour(juce::Colour(0xffd8ffb0).withAlpha(0.15f + 0.25f * (float)((i * 7) % 5) / 5.0f));
        g.fillEllipse(xx - 0.9f, yy - 0.9f, 1.8f, 1.8f);
    }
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
    if (std::abs(a - t.lastA) > 0.0004f || std::abs(breathe - t.lastB) > 0.0004f) {
        t.lastA = a, t.lastB = breathe;
        const int n = t.n;
        const float c = (float)n * 0.5f, ca = std::cos(-a) / breathe, sa = std::sin(-a) / breathe;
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
    const float w = (float)t.n * 0.5f * KX, h = (float)t.n * 0.5f * KY;
    const R r(k.cx - w * 0.5f, k.cy - h * 0.5f, w, h);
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
    static juce::SharedResourcePointer<Skin> sk;
    g.drawImage(sk->bg, R(0, 0, W, H), juce::RectanglePlacement::stretchToFit);
    paintLensLiquid(g, *sk);
    paintAcid(g, *sk);
    const int t = proc.picked.load(), slot = proc.getCurrentProgram();

    /* the lens: the pattern, the clock, the last knob (or MASS and CHAOS) */
    {
        const float pu = 0.5f + 0.5f * std::sin(tsec * 1.6f), e = juce::jlimit(0.0f, 1.0f, energySm);
        const auto c = SP(401, 330);           /* the brain breathes, flares with the beat */
        juce::ColourGradient gl(GREEN.withAlpha(0.10f + 0.10f * pu + 0.35f * e), c.x, c.y, GREEN.withAlpha(0.0f), c.x, c.y + 95, true);
        g.setGradientFill(gl);
        g.fillEllipse(c.x - 95, c.y - 95, 190, 190);
        skinText(g, juce::String(slot + 1).paddedLeft('0', 2) + "  " + proc.slotName(slot), SR(391, 184, 300, 30), 21, GREEN);
        juce::String clock = "- " + juce::String(juce::roundToInt(proc.bpmNow.load())) + " BPM  ";
        clock += proc.hostPlaying.load() ? "HOST" : proc.playing.load() ? "PLAYING" : "STOPPED";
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
    if (proc.playing.load() || proc.hostPlaying.load()) {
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
