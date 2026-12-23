// ScalaTuner (DPF version): stereo autotuner that snaps pitch to Scala (.scl) scales.
// Copyright (C) 2026 tjingboem productions. GPL v3 or later.
// Pitch tracking core: zita-at1 0.8.2, Copyright (C) 2010-2024 Fons Adriaensen (GPL v3).
#pragma once

// While the older Xlib/cairo ScalaTuner exists next to this one, this build has its own
// name and ID so both can be installed and compared in the host.
#define DISTRHO_PLUGIN_NAME     "ScalaTuner"
#define DISTRHO_PLUGIN_URI      "https://tjingboem.github.io/plugins/scalatuner-dpf"
#define DISTRHO_PLUGIN_CLAP_ID  "org.tjingboem.scalatuner.dpf"   // kept when the name lost "DPF" (23 Dec 2026): projects find the plug-in by this ID
#define DISTRHO_PLUGIN_BRAND    "tjingboem"
#define DISTRHO_PLUGIN_LABEL    "ScalaTuner"
#define DISTRHO_PLUGIN_LICENSE  "GPL-3.0-or-later"
#define DISTRHO_PLUGIN_VERSION  "0, 2, 0"

#define DISTRHO_PLUGIN_NUM_INPUTS   2
#define DISTRHO_PLUGIN_NUM_OUTPUTS  2

#define DISTRHO_PLUGIN_IS_SYNTH         0
#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_UI_USE_NANOVG           1
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1     // held notes = the notes the pitch may go to
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 0
#define DISTRHO_PLUGIN_WANT_TIMEPOS     0
#define DISTRHO_PLUGIN_WANT_STATE       1     // "scale" (the name) and "rescan" (folders changed)
#define DISTRHO_PLUGIN_WANT_LATENCY     1     // the Lookahead setting delays the sound

#define DISTRHO_PLUGIN_NUM_PARAMETERS   20    // 14 settings + 6 read-only displays (see ScalaTunerPlugin.cpp)

#define DISTRHO_UI_DEFAULT_WIDTH   760
#define DISTRHO_UI_DEFAULT_HEIGHT  444

#define DISTRHO_PLUGIN_CLAP_FEATURES "audio-effect", "pitch-correction", "stereo"
