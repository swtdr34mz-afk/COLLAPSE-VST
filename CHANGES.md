# Changes

## Unreleased

## 1.7
- In D4WN: patterns of yours that BEAT can't show (tracks of 13 or 15 steps) are safe now. BEAT could take one for an empty pattern and write over it. <!-- no-announce -->

## 1.6
- UNDO and REDO beside RESET, for steps, RESET and LOAD (Ctrl/Cmd + Z, with Shift to go forward). <!-- no-announce -->
- In D4WN, BEAT shows the pattern: the physics stay the machine's - every hit still pushes its neighbours, drifts and bounces. <!-- no-announce -->

## 1.5
- Uses almost no CPU while nothing plays (it kept calculating the silent plate and room before). <!-- no-announce -->

## 1.4
- Fix: with a DAW's clock every step now plays exactly once - at some buffer sizes and tempos steps came twice or not at all, also when the DAW loops. <!-- no-announce -->

## 1.3
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.2
- Fix: the window opens again at once - the drawn panel stays ready while the plugin is loaded instead of being drawn anew every time <!-- no-announce -->

## 1.1
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 1.0.15
- Look: the Ko-fi cup has a rim now. <!-- no-announce -->

## 1.0.14
- PLAY and STOP now work while the DAW plays: STOP takes the pattern out, PLAY drops it back in on the next bar, in sync
- Drag the pattern name into your DAW to get the pattern as a MIDI clip (GM drum notes, accents, swing), or save it from the pattern list

## 1.0.13
- LEVEL now really sets an instrument's loudness: in decibels (from off up to +8 dB), shown as dB, and its room follows it
- The output limiter starts later (-6 dBFS instead of -9), so level changes are no longer squashed away

## 1.0.12
- New: a small Ko-fi button beside the ? (and "Support me on Ko-fi" in its menu). <!-- no-announce -->
- New: the Mac app has its own icon. <!-- no-announce -->
- Fix: built with JUCE 8.0.15 (window under Wine). <!-- no-announce -->

## 1.0.11
- The STUDIO view is now called SOUND (every page of the picked instrument at once)

## 1.0.10
- Fix: presets you moved or deleted (e.g. the Legacy folder) no longer come back on the next start or update. <!-- no-announce -->

## 1.0.9
- SWTD Link: in the D4WN DAW the step rack names its lanes after the eight instruments and locks their own knobs per lane <!-- no-announce -->

## 1.0.8
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 1.0.7
- HiDPI screens (Cubase on Windows at 150 % or 200 %): the window fits the screen, resize corner included <!-- no-announce -->

## 1.0.6
- Your own files (presets, settings) now live together in one main folder, Documents/swtdr34mz/<plugin>, instead of a folder per plugin directly in Documents. An existing folder moves in by itself on the first start. <!-- no-announce -->

## 1.0.5
- New: the manual is now inside the plugin. "?" → Manual opens it right on the panel, no internet needed (Esc or X closes it). The online manual with pictures is still one click away. <!-- no-announce -->

## 1.0.4
- Mac: the standalone app no longer crashes when you press "Bluetooth MIDI" in the Audio/MIDI settings - macOS now asks once for Bluetooth access and Bluetooth MIDI devices work <!-- no-announce -->

## 1.0.3
- Fix: knobs and caps are fully solid - nothing shows through them anymore.

## 1.0.2
- The picked instrument keeps its own name in the glowing ring (it always said KICK)
- Much lighter on the CPU: the knobs are only redrawn when turned, the liquid and the acid take turns between frames

## 1.0.1
- The ? button opens the COLLAPSE plugin manual (it opened the FM-1 mod's)

## 1.0.0
- COLLAPSE is an original creation by swtdr34mz: it started life as a mod for the M-Vave FM-1 and now grows up into a full plugin
- A drum machine without samples: eight bodies of mass, springs and metal get struck, ring and shove each other through a living web (kick, snare, hats, glitch, perc, bass, PLATE and STRING)
- 16 pattern slots, 64 steps per track, PERFORM pads, MUTATE, MIDI in on the General MIDI drum notes, 8 stereo outs
- Fat and warm on purpose: thick mids, soft highs, GLUE tape, WEIGHT for the low end, WIDTH from the physics itself, every saturation at 16x
- Ear and speaker guard: nothing keeps ringing after STOP, harsh highs are tamed, the output never goes over -3 dBFS
- An alien biomech pod that lives: knobs turn under a light that stays put, a brain floats in the lens, green acid flows and pulses like blood
- Windows VST3
- Closing the host with COLLAPSE open no longer crashes it

