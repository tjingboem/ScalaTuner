// ScalaTuner (DPF version): the parameters, shared by the plug-in and the window.
// Copyright (C) 2026 tjingboem productions. GPL v3 or later.
#pragma once
#include <math.h>
#include <stdio.h>

enum Param {
    P_ROOT, P_TUNE, P_BIAS, P_SMOOTH, P_CORR, P_OFFS, P_MODE,
    P_MINHZ, P_MAXHZ, P_THRESH, P_LOOK, P_HOLD, P_DETECT, P_LOCK,
    // read-only displays, written by the audio thread (note = MIDI note number of the target
    // step, error in semitones, freq = detected pitch in Hz, 0 = no pitch found)
    P_OUT_NOTE_L, P_OUT_ERR_L, P_OUT_FREQ_L, P_OUT_NOTE_R, P_OUT_ERR_R, P_OUT_FREQ_R,
    P_COUNT,
    P_SETTINGS = P_LOCK + 1
};

struct ParamInfo
{
    const char *name;
    float min, max, def;
    bool  stepped;
};

static const ParamInfo param_info [P_COUNT] = {
    { "Scale Root",    0,    127,  60,   true  },
    { "A Reference",   400,  480,  440,  false },
    { "Bias",          0,    1,    0.5f, false },
    { "Smoothing",     0.02f, 0.5f, 0.1f, false },
    { "Correction",    0,    1,    1,    false },
    { "Offset",       -2,    2,    0,    false },
    { "Mode",          0,    2,    0,    true  },
    { "Lowest Pitch",  50,   500,  75,   false },
    { "Highest Pitch", 200,  4000, 1200, false },
    { "Threshold",    -90,  -20,  -50,   false },
    { "Lookahead",     0,    4,    0,    true  },
    { "Hold",          0,    3,    0,    true  },
    { "Detector",      0,    1,    0,    false },
    { "Lock",          0,    1,    0,    true  },
    { "Note L",       -1000, 1000, -1000, false },
    { "Error L",      -12,   12,   0,    false },
    { "Pitch L",       0,    20000, 0,   false },
    { "Note R",       -1000, 1000, -1000, false },
    { "Error R",      -12,   12,   0,    false },
    { "Pitch R",       0,    20000, 0,   false },
};

#define NOTE_NONE (-1000)

static inline void note_name (int m, char *buf, size_t n)
{
    static const char *nn [12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (m <= NOTE_NONE / 2) { snprintf (buf, n, "-"); return; }
    int pc = ((m % 12) + 12) % 12, oct = (m - pc) / 12 - 1;
    snprintf (buf, n, "%s%d", nn [pc], oct);
}
