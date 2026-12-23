// ScalaTuner (DPF version): stereo autotuner that snaps pitch to Scala (.scl) scales.
// Copyright (C) 2026 tjingboem productions
//
// This program is free software: you can redistribute it and/or modify it under the
// terms of the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version. It is
// distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even
// the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License (the file LICENSE) for more details.
//
// Pitch tracking core: zita-at1 0.8.2, Copyright (C) 2010-2024 Fons Adriaensen (GPL v3).
//
// The audio part is the one of the older ScalaTuner (../../src/plugin.cc, process()),
// moved into DPF's plug-in class. Differences:
//  - the chosen scale is a STATE ("scale" = the name of the .scl file), not a parameter;
//  - the live displays (detected pitch, target note, error) are read-only parameters;
//  - the window runs in DPF (NanoVG), see ScalaTunerUI.cpp.
#include "DistrhoPlugin.hpp"
#include "params.h"
#include "scale_library.h"
#include "retuner.h"
#include "scl.h"
#include "project_scales.h"   // [PROJECT-SCALES]
#include <atomic>
#include <mutex>
#include <thread>
#include <chrono>

START_NAMESPACE_DISTRHO

static std::mutex fftw_lock;   // the FFTW planner is not thread-safe

class ScalaTunerPlugin : public Plugin
{
public:
    ScalaTunerPlugin() : Plugin (P_COUNT, 0, 3)
    {
        for (int i = 0; i < P_COUNT; i++) fVal [i] = param_info [i].def;
        fCur.twelve_tet ();
        fLocal.twelve_tet ();
        fLib.load_settings ();
        fLib.scan ();
        createRetuners (getSampleRate ());
        fQuit = false;
        fLoader = std::thread ([this] { loaderMain (); });
    }

    ~ScalaTunerPlugin () override
    {
        fQuit = true;
        if (fLoader.joinable ()) fLoader.join ();
        std::lock_guard<std::mutex> lk (fftw_lock);
        delete fRt [0];
        delete fRt [1];
    }

protected:
    const char *getLabel () const override { return DISTRHO_PLUGIN_LABEL; }
    const char *getDescription () const override
    {
        return "Stereo autotuner that snaps pitch to Scala (.scl) scales. Core: zita-at1 by Fons Adriaensen.";
    }
    const char *getMaker () const override { return DISTRHO_PLUGIN_BRAND; }
    const char *getHomePage () const override { return ""; }
    const char *getLicense () const override { return DISTRHO_PLUGIN_LICENSE; }
    uint32_t getVersion () const override { return d_version (0, 2, 0); }
    int64_t getUniqueId () const override { return d_cconst ('S', 'c', 'T', 'D'); }

    void initParameter (uint32_t i, Parameter &p) override
    {
        const ParamInfo &pi = param_info [i];
        p.name = pi.name;
        {   // symbol: the name without spaces
            static char sym [P_COUNT][24];
            int k = 0;
            for (const char *c = pi.name; *c && k < 22; c++) if (*c != ' ') sym [i][k++] = *c;
            sym [i][k] = 0;
            p.symbol = sym [i];
        }
        p.ranges.min = pi.min;
        p.ranges.max = pi.max;
        p.ranges.def = pi.def;
        if (i >= P_SETTINGS)
        {
            p.hints = kParameterIsOutput;
            return;
        }
        p.hints = kParameterIsAutomatable;
        if (pi.stepped) p.hints |= kParameterIsInteger;
        if (i == P_MODE)
        {
            setEnum (p, { "Auto", "MIDI", "Manual" });
        }
        else if (i == P_LOCK)
        {
            setEnum (p, { "Off", "On" });
        }
        else if (i == P_HOLD)
        {
            setEnum (p, { "Off", "0.5 s", "2 s", "Forever" });
        }
    }

    float getParameterValue (uint32_t i) const override { return fVal [i]; }
    void setParameterValue (uint32_t i, float v) override { if (i < P_COUNT) fVal [i] = v; }

    void initState (uint32_t index, State &s) override
    {
        if (index == 0)      { s.key = "scale"; s.label = "Scale"; s.defaultValue = "12-TET"; }
        else if (index == 1) { s.key = "rescan"; s.label = "Scale folders changed"; s.defaultValue = "0"; }
        // The scale itself, kept in the project: "<name>\n<the scale as .scl text>". When it is there and its name is the chosen
        // one, it is used and the scale files of this computer are not needed (a project moved to another computer keeps its tuning).
        else                 { s.key = "scaleData"; s.label = "The chosen scale, kept in the project"; s.defaultValue = ""; }
    }

    void setState (const char *key, const char *value) override
    {
        if (!strcmp (key, "scale"))
        {
            std::lock_guard<std::mutex> lk (fWantMtx);
            fWant = value;
        }
        else if (!strcmp (key, "scaleData"))
        {
            std::lock_guard<std::mutex> lk (fWantMtx);
            fWantData = value;
        }
        else if (!strcmp (key, "rescan"))
        {
            // The window changed the folder list (it saved the settings file): read it again.
            ScaleLibrary lib;
            lib.load_settings ();
            lib.project_dir = project_scales::current ();   // [PROJECT-SCALES]
            lib.scan ();
            std::lock_guard<std::mutex> lk (fNamesMtx);
            fLib = lib;
        }
    }

    void sampleRateChanged (double sr) override { createRetuners (sr); }

    void activate () override
    {
        memset (fHeld, 0, sizeof (fHeld));
        fTabValid = false;
        fSeenGen = 0;
    }

    void run (const float **inputs, float **outputs, uint32_t frames,
              const MidiEvent *midi, uint32_t midiCount) override
    {
        for (uint32_t i = 0; i < midiCount; i++)
        {
            const MidiEvent &e = midi [i];
            if (e.size < 3) continue;
            const uint8_t *d = e.size > MidiEvent::kDataSize ? e.dataExt : e.data;
            int st = d [0] & 0xf0, k = d [1] & 127;
            if (st == 0x90 && d [2] > 0) fHeld [k]++;
            else if (st == 0x80 || st == 0x90) { if (fHeld [k] > 0) fHeld [k]--; }
            else if (st == 0xb0 && (k == 123 || k == 120)) memset (fHeld, 0, sizeof (fHeld));
        }
        if (!fRt [0] || !fRt [1])
        {
            for (int c = 0; c < 2; c++) memset (outputs [c], 0, frames * sizeof (float));
            return;
        }

        // Scale table: refresh when the loader published a new scale or the root moved.
        int root = (int)lrintf (fVal [P_ROOT]);
        if (fMtx.try_lock ())
        {
            if (fCurGen != fSeenGen)
            {
                fLocal = fCur;
                fSeenGen = fCurGen;
                fTabValid = false;
            }
            fMtx.unlock ();
        }
        if (!fTabValid && fSeenGen == 0) fLocal.twelve_tet ();
        if (!fTabValid || root != fTabRoot)
        {
            TabInfo ti = scl_build (&fLocal, root, fTab, TAB_MAX);
            fTabN = ti.n;
            fTabKmin = ti.kmin;
            fTabRoot = root;
            fTabValid = true;
            double period = fLocal.oct [fLocal.n - 1];
            fMaxDist = (float)(period / 2 + 0.02 > 1.0 ? period / 2 + 0.02 : 1.0);   // half a period is the largest gap
            for (int c = 0; c < 2; c++) fRt [c]->set_table (fTab, fTabN);
        }

        // Allowed notes. A held MIDI key stands for a note of the scale in every octave
        // (its pitch class): step = key - root, counted within one period.
        int mode = (int)lrintf (fVal [P_MODE]);
        const int ns = fLocal.n;
        bool any = false;
        memset (fCls, 0, ns);
        for (int m = 0; m < 128; m++)
            if (fHeld [m])
            {
                int r = (((m - root) % ns) + ns) % ns;
                fCls [r] = 1;
                any = true;
            }
        const int words = (fTabN + 31) / 32;
        if (mode == 2 || (mode == 0 && !any))
            for (int w = 0; w < words; w++) fAct [w] = 0xffffffffu;
        else
        {
            memset (fAct, 0, words * sizeof (unsigned int));
            for (int e = 0; e < fTabN; e++)
            {
                int r = (((fTabKmin + e) % ns) + ns) % ns;
                if (fCls [r]) fAct [e >> 5] |= 1u << (e & 31);
            }
        }

        int look = (int)lrintf (fVal [P_LOOK]);
        if (look != fLookApplied)
        {
            fLookApplied = look;
            fRt [0]->set_lookahead (look);
            fRt [1]->set_lookahead (look);
            setLatency (fRt [0]->latency ());
        }

        for (int c = 0; c < 2; c++)
        {
            Retuner *r = fRt [c];
            r->set_refpitch (fVal [P_TUNE]);
            r->set_notebias (fVal [P_BIAS]);
            r->set_corrfilt (fVal [P_SMOOTH]);
            r->set_corrgain (fVal [P_CORR]);
            r->set_corroffs (fVal [P_OFFS]);
            r->set_range (fVal [P_MINHZ], fVal [P_MAXHZ]);
            r->set_threshold (fVal [P_THRESH]);
            r->set_lock (lrintf (fVal [P_LOCK]) != 0);
            r->set_looseness (fVal [P_DETECT]);   // 0 = Clear ... 1 = Loose
            static const float hold_s [4] = { 0.f, 0.5f, 2.f, -1.f };
            int hi = (int)lrintf (fVal [P_HOLD]);
            r->set_hold (hold_s [hi < 0 ? 0 : hi > 3 ? 3 : hi]);
            r->set_active (fAct);
            r->set_maxdist (fMaxDist);
        }

        uint32_t done = 0;
        while (done < frames)
        {
            uint32_t n = frames - done;
            if (n > kMaxFrames) n = kMaxFrames;
            for (int c = 0; c < 2; c++)
            {
                memcpy (fScratch [c], inputs [c] + done, n * sizeof (float));   // input may be the output buffer
                fRt [c]->process (n, fScratch [c], outputs [c] + done);
            }
            done += n;
        }

        for (int c = 0; c < 2; c++)
        {
            Retuner *r = fRt [c];
            const int e = r->get_note ();   // table entry -> the key that plays that step
            const bool voiced = r->voiced () && r->get_cycle () > 0;
            fVal [P_OUT_NOTE_L + 3 * c] = (e >= 0 && voiced) ? (float)(root + fTabKmin + e) : (float)NOTE_NONE;
            fVal [P_OUT_ERR_L  + 3 * c] = voiced ? r->get_error () : 0.f;
            fVal [P_OUT_FREQ_L + 3 * c] = voiced ? (float)(getSampleRate () / r->get_cycle ()) : 0.f;
        }
    }

private:
    static constexpr uint32_t kMaxFrames = 8192;

    // DPF owns (and deletes) the array of an enumeration: it must come from new[].
    static void setEnum (Parameter &p, std::initializer_list<const char *> names)
    {
        ParameterEnumerationValue *v = new ParameterEnumerationValue [names.size ()];
        uint8_t k = 0;
        for (const char *n : names) { v [k].value = (float)k; v [k].label = n; k++; }
        p.enumValues.count = k;
        p.enumValues.restrictedMode = true;
        p.enumValues.values = v;
    }

    void createRetuners (double sr)
    {
        std::lock_guard<std::mutex> lk (fftw_lock);
        delete fRt [0];
        delete fRt [1];
        fRt [0] = new Retuner ((int)sr);
        fRt [1] = new Retuner ((int)sr);
        fLookApplied = (int)lrintf (fVal [P_LOOK]);
        fRt [0]->set_lookahead (fLookApplied);
        fRt [1]->set_lookahead (fLookApplied);
        setLatency (fRt [0]->latency ());
        fTabValid = false;
        fSeenGen = 0;
    }

    // Reads the file of the wanted scale in this thread, never in the audio thread.
    void loaderMain ()
    {
        std::string loadedName = "\x01", loadedPath, loadedData;
        std::string libProject;   // [PROJECT-SCALES] the project Scales folder the library was scanned with
        while (!fQuit)
        {
            // [PROJECT-SCALES] another project folder became known (loading, choosing, saving): scan again
            {
                std::string pd = project_scales::current ();
                if (pd != libProject)
                {
                    ScaleLibrary lib;
                    lib.load_settings ();
                    lib.project_dir = pd;
                    lib.scan ();
                    std::lock_guard<std::mutex> lk (fNamesMtx);
                    fLib = lib;
                    libProject = pd;
                }
            }
            std::string want, data;
            {
                std::lock_guard<std::mutex> lk (fWantMtx);
                want = fWant;
                data = fWantData;
            }
            // The scale kept in the project counts when it is the one that was chosen ("<name>\n<text>").
            std::string body;
            {
                size_t nl = data.find ('\n');
                if (nl != std::string::npos && data.compare (0, nl, want) == 0) body = data.substr (nl + 1);
            }
            std::string path;
            {
                std::lock_guard<std::mutex> lk (fNamesMtx);
                int idx = fLib.index_of (want);
                if (idx > 0) path = fLib.paths [idx - 1];
            }
            if (want != loadedName || path != loadedPath || body != loadedData)
            {
                Scl *tmp = new Scl;
                const bool fromProject = !body.empty () && scl_parse_text (body.c_str (), tmp);
                if (!fromProject && (path.empty () || !scl_load (path.c_str (), tmp))) tmp->twelve_tet ();
                {
                    std::lock_guard<std::mutex> lk (fMtx);
                    fCur = *tmp;
                    fCurGen++;
                }
                delete tmp;
                loadedName = want;
                loadedPath = path;
                loadedData = body;
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (20));
        }
    }

    float fVal [P_COUNT];

    ScaleLibrary fLib;
    std::mutex   fNamesMtx;
    std::string  fWant = "12-TET";
    std::string  fWantData;            // [PROJECT-SCALE] "<name>\n<.scl text>" of the scale kept in the project
    mutable std::mutex fWantMtx;

    std::mutex   fMtx;                 // loader writes fCur, audio try_locks
    Scl          fCur;
    uint32_t     fCurGen = 0;
    std::thread  fLoader;
    std::atomic<bool> fQuit { false };

    Retuner *fRt [2] = { nullptr, nullptr };
    float    fScratch [2][kMaxFrames];
    int      fHeld [128] = {};
    Scl      fLocal;
    uint32_t fSeenGen = 0;
    int      fTabRoot = 60;
    bool     fTabValid = false;
    float    fTab [TAB_MAX];
    int      fTabN = 0, fTabKmin = 0;
    float    fMaxDist = 1.f;
    unsigned int fAct [TAB_MAX / 32];
    unsigned char fCls [SCL_MAX];
    int      fLookApplied = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScalaTunerPlugin)
};

Plugin *createPlugin () { return new ScalaTunerPlugin (); }

// [PROJECT-SCALES] the hook of the patched DPF CLAP wrapper (port/dpf-patch); see project_scales.h
typedef bool (*d_stateFilterFunc) (const void*, const char*, const char*, int, char*, size_t);
extern d_stateFilterFunc d_stateFilter;
static const struct StProjectScalesInit { StProjectScalesInit () { d_stateFilter = &project_scales::stateFilter; } } sStProjectScalesInit;

END_NAMESPACE_DISTRHO
