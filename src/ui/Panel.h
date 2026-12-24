/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The panel: a device from another star. Smoked chrome grown like bone: a round lens where the spring web hangs as a
 * hologram, a cluster of chrome keys for the transport, the two macro dials, a pod of controls (eight pages as tabs,
 * or STUDIO: all of them at once), and the sequencer's pod below; ribs, cables and sinews between them, veins of light
 * that pulse when the web moves. Laid out in units (1440 x 900), scaled to the window; a section's name zooms it.
 * The still parts are rendered once per size (ui/Look.h), the moving ones each frame. */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SwtdHelp.h"
#include "Look.h"
#include "BioDisplay.h"
#include <map>

class CollapseProcessor;

namespace cui
{
constexpr float W = 1440.0f, H = 900.0f;

class Panel : public juce::Component, private juce::Timer
{
public:
    explicit Panel(CollapseProcessor &p);
    ~Panel() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    void mouseMove(const juce::MouseEvent &) override;

    swtd::Found find(juce::Point<int> p);       /* for the tooltips and the value entry */
    void poll() { timerCallback(); }            /* (the snapshot's: one frame without a message loop) */
    void setStudio(bool s) { studio = s; repaint(); }
    void zoomTo(int section) { zoom = section; zoomT = section >= 0 ? 1.0f : 0.0f; repaint(); }

    enum Tab { T_SOUND, T_ENGINE, T_EXCITE, T_MOTION, T_WEB, T_MASTER, T_MUTATE, T_MIX, T_CLOCK, NTABS };
    enum Section { S_LENS, S_POD, S_SEQ, NSEC };
    static juce::Rectangle<float> sectionRect(int s);

private:
    struct Knob {
        int param;
        float cx, cy, r;
        int style;                               /* 0 chrome, 1 dark glass */
        const char *label;
        int spr = -1;                            /* the skin's sprite (the picture's own knob), -1 none */
    };
public:   /* (the processor keeps it alive while the plugin is loaded) */
    struct Skin {                                /* the approved picture, cleaned, and its live parts */
        Skin();
        juce::Image bg, knob[9], stepOn[3], pageOn, tabOn, ring;
        struct Turn {                            /* a knob that really turns: its body turns, the room's light stays */
            int n = 0;
            std::vector<float> rgba, light;      /* the body (premultiplied, 0..1) and the light on it (luminance) */
            juce::Image spec, out;               /* the highlights (they stay), the knob as drawn now */
            float lastA = 1e9f, lastB = 1e9f;
        } turn[9];
        std::vector<float> lens;                 /* the lens's glass (2x, rgb), for the liquid */
        int lensN = 0;
        juce::Image lensOut, acidOut;
        std::vector<unsigned char> acidMask, acidPhase;
        int acidW = 0, acidH = 0;
        struct Flow {                            /* a marked place where the acid flows */
            int x0, y0, x1, y1;
            float dx, dy;
            std::vector<float> m;
            juce::Image out;
        };
        std::vector<Flow> flows;
        std::vector<unsigned char> src;          /* the clean picture at 1x (rgb), what the flow moves */
        std::vector<juce::Point<float>> tips;    /* where drops form */
        juce::Image brain, caustic;
    };
private:
    static juce::Rectangle<float> skinSection(int s);
    void skinText(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, float size, juce::Colour c,
                  juce::Justification j = juce::Justification::centred);
    void paintSkin(juce::Graphics &g);
    void paintAcid(juce::Graphics &g, Skin &sk);
    void paintLensLiquid(juce::Graphics &g, Skin &sk);
    void paintFlow(juce::Graphics &g, Skin &sk);
    unsigned frameNo = 0;                        /* (the moving parts take turns between frames) */
    void paintDrops(juce::Graphics &g, Skin &sk);
    void drawTurnedKnob(juce::Graphics &g, Skin &sk, const Knob &k, float angle);
    void paintZoomOverlay(juce::Graphics &g);
    enum Btn { B_NONE = -1, B_PLAY, B_STOP, B_PREV, B_NEXT, B_PERFORM, B_TAB0, B_INST0 = B_TAB0 + NTABS,
               B_MUTE0 = B_INST0 + 8, B_STEP0 = B_MUTE0 + 8, B_PAGE0 = B_STEP0 + 16, B_XPAD0 = B_PAGE0 + 4,
               B_PATNAME = B_XPAD0 + 5, B_SAVE, B_LOAD, B_RESET, B_UNDO, B_REDO, B_MODE, B_STUDIO, B_ZLENS, B_ZPOD, B_ZSEQ, NBTN };
    struct Button {
        int id;
        juce::Rectangle<float> r;
        bool round;
    };

    std::vector<Knob> knobs() const;
    std::vector<Button> buttons() const;
    void skinKnobs(std::vector<Knob> &k) const;
    void skinButtons(std::vector<Button> &b) const;
    juce::AffineTransform toScreen() const;      /* units -> pixels (with the zoom) */
    juce::Point<float> toUnits(juce::Point<float> px) const;
    int knobAt(juce::Point<float> u) const;
    int buttonAt(juce::Point<float> u) const;
    void press(int b, const juce::MouseEvent &e);
    void patternMenu();
    void midiDialog();
    bool nameDown = false;
    void saveDialog();
    void loadDialog();
    void timerCallback() override;

    void drawDynamic(juce::Graphics &g);
    void drawLens(juce::Graphics &g);
    void drawKnob(juce::Graphics &g, const Knob &k);
    void drawPod(juce::Graphics &g);
    void drawSeq(juce::Graphics &g);
    void drawTransport(juce::Graphics &g);
    void drawGlow(juce::Graphics &g);            /* what shines: into a small layer, blurred, laid over */
    /* the organic parts, made once per density (ui/Organic.h) */
    const juce::Image &knobImage(int param, float r, int style);
    const juce::Image &podImage(int key, float w, float h, juce::Colour tint);
    struct Drip { float x, y, free, len, w, period, ph; };
    std::vector<Drip> drips;                     /* the living drips under the metal's lower edges */
    void drawDrips(juce::Graphics &g);
    struct Nerve { float x1, y1, x2, y2, d; };
    std::vector<Nerve> neural;                   /* the neural tree in the lens */
    void drawNeural(juce::Graphics &g);
    void drawPod(juce::Graphics &g, int key, juce::Rectangle<float> r, juce::Colour tint, juce::Colour light, float lit);
    void text(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float size, juce::Colour c,
              juce::Justification j = juce::Justification::centred, bool bold = true);

    CollapseProcessor &proc;
    juce::SharedResourcePointer<Look> look;
    juce::SharedResourcePointer<Skin> skin;     /* the picture and its moving parts (freed with the last window, before the host unloads us) */
    juce::Image bg;
    float bgMade = 0.0f;
    std::map<long, juce::Image> parts;
    float partsMade = 0.0f;
    juce::uint32 resizedAt = 0;
    std::unique_ptr<BioDisplay> lensD, tabsD, patD;   /* the living displays */
    float tsec = 0.0f;
    int zoom = -1;
    float zoomT = 0.0f;                          /* 0 .. 1: the zoom's glide */
    int tab = T_SOUND;
    bool studio = false;
    int dragKnob = -1;
    float dragStart = 0.0f, dragValue = 0.0f;
    int held = -1;                               /* a PERFORM pad held */
    int lastTouched = -1;                        /* the knob last moved: its sweetspot big in the lens */
    juce::uint32 touchedAt = 0;
    float phase = 0.0f;                          /* the veins' pulse, the hologram's turn */
    float energySm = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> dialog;
};
} // namespace cui
