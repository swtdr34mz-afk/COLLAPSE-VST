/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz */
/* THE CLOCK. A DAW's position is only roughly the last one plus the block (rounded to ticks, a float, jitter): taken as
 * it is, a step on the seam of two blocks plays twice or not at all. So every block starts exactly where the last one
 * ended, small differences are made up over the next ones, and a real jump (a loop, a click in the timeline) is
 * followed. A host that tells no position is counted here. */
#pragma once
#include <algorithm>
#include <cmath>

struct HostClock {
    double from = 0.0, to = 0.0;    /* this block, in beats */
    double lap = 0.0;               /* the DAW went round a loop: so many beats back (0: it did not) */
    bool jumped = false;            /* it went somewhere else (a loop too) */

    void stop() { run = false; }
    /* len: the block in beats; share: how much of a difference is made up in this block (0..1) */
    void block(bool tells, double host, double len, double share)
    {
        jumped = false;
        lap = 0.0;
        if (!tells)
            host = run ? now : 0.0;
        if (!run || std::fabs(host - now) > 0.03 + 0.25 * len) {
            if (run) {
                /* a loop goes on exactly where the last block ended, one loop earlier: its first step was played
                 * already if that block reached past the loop's end, else it plays now */
                const double gone = now - host, q = std::round(gone * 4.0) / 4.0, fine = std::round(gone * 96.0) / 96.0;
                jumped = true;
                /* (loops are sixteenths long as a rule: taken so even if the host counts a little beside us) */
                lap = q > 0.0 && std::fabs(gone - q) < 0.012 ? q : fine > 0.0 && std::fabs(gone - fine) < 0.002 ? fine : 0.0;
                now = lap > 0.0 ? now - lap : grid(host);
            } else
                now = grid(host);
        }
        run = true;
        from = now;
        now = to = from + len + std::clamp((host - from) * std::min(1.0, share), -0.5 * len, 0.5 * len);
    }

private:
    double now = 0.0;
    bool run = false;
    /* (a start a hair past a step plays it) */
    static double grid(double b)
    {
        const double g = std::round(b * 96.0) / 96.0;
        return std::fabs(b - g) < 0.002 ? g : b;
    }
};
