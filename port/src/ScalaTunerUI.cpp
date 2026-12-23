// ScalaTuner (DPF version): the window, drawn with DPF's NanoVG.
// Copyright (C) 2026 tjingboem productions. GPL v3 or later.
//
// A port of ../../src/gui.cc (Xlib + cairo): same layout, colours and behaviour, so the two
// can be compared side by side. Coordinates and colours are taken over one to one.
#include "DistrhoUI.hpp"
#include "params.h"
#include "scale_library.h"
#include "scl.h"
#include "project_scales.h"   // [PROJECT-SCALES]
#include "NotoSansData.h"
#include <algorithm>
#include <chrono>
#include <math.h>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

namespace {

enum { W = 760, H = 444 };

// Layout (as in gui.cc)
const int LX = 12, LY = 46, LW = 290, LH = 386;      // scale browser
const int ROW_H = 22, SEARCH_H = 26;
const int RX = 318, RW = 430;                         // right column

struct Slider { int param; int y; bool log; int page; };
const Slider sliders [] = {
    { P_ROOT,   236, false, 0 },
    { P_TUNE,   266, false, 0 },
    { P_BIAS,   296, false, 0 },
    { P_SMOOTH, 326, true,  0 },
    { P_CORR,   356, false, 0 },
    { P_OFFS,   386, false, 0 },
    { P_MINHZ,   78, true,  1 },
    { P_MAXHZ,  104, true,  1 },
    { P_THRESH, 130, false, 1 },
    { P_DETECT, 156, false, 1 },
    { P_LOOK,   182, false, 1 },
    { P_HOLD,   208, false, 1 },
    { P_LOCK,   234, false, 1 },
};
const int NSL = 13;
const int TAB_X = RX + RW - 176, TAB_Y = 10, TAB_W = 84, TAB_H = 26;
const int SL_X = RX + 110, SL_W = RW - 110 - 120, SL_H = 10;

// NanoVG's font size is the line height (ascent + descent), cairo's is the em size: scale to look alike.
const float FS = 1.362f;   // Noto Sans: ascent + descent = 1.362 em

long now_ms ()
{
    using namespace std::chrono;
    return (long)duration_cast<milliseconds> (steady_clock::now ().time_since_epoch ()).count ();
}

double slider_norm (const Slider &s, double v)
{
    const ParamInfo &pi = param_info [s.param];
    if (s.log) return (log (v) - log (pi.min)) / (log (pi.max) - log (pi.min));
    return (v - pi.min) / (pi.max - pi.min);
}

double slider_value (const Slider &s, double n)
{
    const ParamInfo &pi = param_info [s.param];
    if (n < 0) n = 0;
    if (n > 1) n = 1;
    if (s.log) return exp (log (pi.min) + n * (log (pi.max) - log (pi.min)));
    return pi.min + n * (pi.max - pi.min);
}

void pop_utf8 (std::string &s)
{
    while (!s.empty ())
    {
        unsigned char c = (unsigned char)s.back ();
        s.pop_back ();
        if ((c & 0xC0) != 0x80) break;
    }
}

}   // namespace

class ScalaTunerUI : public UI
{
public:
    ScalaTunerUI () : UI (W, H)
    {
        fFont = createFontFromMemory ("noto", NotoSans_Regular_ttf, NotoSans_Regular_ttf_len, false);
        for (int i = 0; i < P_COUNT; i++) fVal [i] = param_info [i].def;
        fLib.load_settings ();
        fLib.project_dir = project_scales::current ();   // [PROJECT-SCALES]
        fLib.scan ();
        fScl.twelve_tet ();
        rebuildList ();
    }

protected:
    // ---------------------------------------------------------------- host -> window

    void parameterChanged (uint32_t index, float value) override
    {
        if (index < P_COUNT) fVal [index] = value;
    }

    void stateChanged (const char *key, const char *value) override
    {
        if (!strcmp (key, "scale"))
        {
            if (fScaleName != value)
            {
                fScaleName = value;
                loadScl ();
                scrollToSelected ();
            }
        }
        else if (!strcmp (key, "scaleData"))
        {
            fDataText = value ? value : "";
            loadScl ();
        }
        else if (!strcmp (key, "rescan"))
        {
            fLib.load_settings ();
            fLib.project_dir = project_scales::current ();   // [PROJECT-SCALES]
            fLib.scan ();
            rebuildList ();
            loadScl ();
            scrollToSelected ();
        }
    }

    void uiIdle () override
    {
        repaint ();   // the displays move all the time
        // [PROJECT-SCALES] the project's Scales folder became known or changed (a save may have made it): scan again
        if (++fProjectCheck >= 15)
        {
            fProjectCheck = 0;
            std::string pd = project_scales::current ();
            if (pd != fLib.project_dir)
            {
                fLib.project_dir = pd;
                fLib.scan ();
                rebuildList ();
                loadScl ();
            }
        }
        // [PROJECT-SCALE] A project made before the scale was kept in it: once the states have arrived, store the scale in the project.
        if (fUpgradeWait > 0 && --fUpgradeWait == 0)
        {
            std::string body;
            if (fScaleName != "12-TET" && !projectScaleBody (body) && fLib.index_of (fScaleName) > 0) sendScaleData ();
        }
    }

    // ---------------------------------------------------------------- helpers

    int currentIndex () const { int i = fLib.index_of (fScaleName); return i < 0 ? 0 : i; }

    // [PROJECT-SCALE] The scale kept in the project ("<name>\n<.scl text>") counts when it is the chosen one, like in the plug-in.
    bool projectScaleBody (std::string &body) const
    {
        size_t nl = fDataText.find ('\n');
        if (nl == std::string::npos || fDataText.compare (0, nl, fScaleName) != 0) return false;
        body = fDataText.substr (nl + 1);
        return !body.empty ();
    }

    // Tells the plug-in the scale itself, so it is saved with the project (empty for 12-TET).
    void sendScaleData ()
    {
        int idx = fLib.index_of (fScaleName);
        std::string out;
        if (idx > 0)
        {
            Scl tmp;
            if (scl_load (fLib.paths [idx - 1].c_str (), &tmp)) out = fScaleName + "\n" + scl_serialize (&tmp);
        }
        fDataText = out;
        setState ("scaleData", out.c_str ());
    }

    void loadScl ()
    {
        std::string body;
        if (projectScaleBody (body))
        {
            Scl tmp;
            if (scl_parse_text (body.c_str (), &tmp)) { fScl = tmp; fSclOk = true; return; }
        }
        int idx = fLib.index_of (fScaleName);
        fSclOk = true;
        if (idx > 0)
        {
            Scl tmp;
            if (scl_load (fLib.paths [idx - 1].c_str (), &tmp)) fScl = tmp;
            else { fScl.twelve_tet (); fSclOk = false; }
        }
        else
        {
            fScl.twelve_tet ();
            if (idx < 0) fSclOk = false;
        }
    }

    void chooseScale (int idx)
    {
        fScaleName = fLib.name_at (idx);
        fDataText.clear ();
        setState ("scale", fScaleName.c_str ());
        sendScaleData ();
        loadScl ();
    }

    int visibleRows () const { return (LH - SEARCH_H - 6) / ROW_H; }

    void rebuildList ()
    {
        fShown.clear ();
        std::string f = ScaleLibrary::lower (fFilter);
        for (int i = 0; i <= fLib.count (); i++)
            if (f.empty () || ScaleLibrary::lower (fLib.name_at (i)).find (f) != std::string::npos)
                fShown.push_back (i);
        int maxs = std::max (0, (int)fShown.size () - visibleRows ());
        fScroll = std::max (0, std::min (maxs, fScroll));
    }

    void scrollToSelected ()
    {
        int cur = currentIndex ();
        int rows = visibleRows ();
        for (size_t i = 0; i < fShown.size (); i++)
            if (fShown [i] == cur)
            {
                if ((int)i < fScroll || (int)i >= fScroll + rows) fScroll = std::max (0, (int)i - rows / 2);
                break;
            }
        rebuildList ();
    }

    // The value of a slider as text (as in plugin.cc: plugin_param_text).
    std::string paramText (int id, double v) const
    {
        char b [128];
        switch (id)
        {
        case P_ROOT:
        {
            char nm [16];
            int n = (int)lrint (v);
            note_name (n, nm, sizeof (nm));
            snprintf (b, sizeof (b), "%s  %.1f Hz", nm, fVal [P_TUNE] * pow (2.0, (n - 69) / 12.0));
            return b;
        }
        case P_TUNE:   snprintf (b, sizeof (b), "%.1f Hz", v); return b;
        case P_BIAS:   snprintf (b, sizeof (b), "%.2f", v); return b;
        case P_SMOOTH: snprintf (b, sizeof (b), "%.3f", v); return b;
        case P_CORR:   snprintf (b, sizeof (b), "%d %%", (int)lrint (v * 100)); return b;
        case P_OFFS:   snprintf (b, sizeof (b), "%+.2f st", v); return b;
        case P_MINHZ:
        case P_MAXHZ:  snprintf (b, sizeof (b), "%.0f Hz", v); return b;
        case P_THRESH: snprintf (b, sizeof (b), "%.0f dB", v); return b;
        case P_LOOK:
        {
            double sr = getSampleRate ();
            int base = sr < 64000 ? 1024 : sr < 128000 ? 2048 : 4096;
            int st = std::max (0, std::min (4, (int)lrint (v)));
            snprintf (b, sizeof (b), st ? "%.0f ms" : "Off  %.0f ms", (base << st) * 1000.0 / sr);
            return b;
        }
        case P_LOCK:   return lrint (v) ? "On" : "Off";
        case P_DETECT:
        {
            if (v < 0.02) return "Clear";
            if (v > 0.98) return "Loose";
            snprintf (b, sizeof (b), "%d %% loose", (int)lrint (v * 100));
            return b;
        }
        case P_HOLD:
        {
            static const char *hn [4] = { "Off", "0.5 s", "2 s", "Forever" };
            int i = (int)lrint (v);
            return hn [i < 0 ? 0 : i > 3 ? 3 : i];
        }
        case P_MODE:
        {
            static const char *mn [3] = { "Auto", "MIDI", "Manual" };
            int i = (int)lrint (v);
            return mn [i < 0 ? 0 : i > 2 ? 2 : i];
        }
        }
        return "";
    }

    // ---------------------------------------------------------------- drawing

    void col (unsigned rgb, double a = 1.0)
    {
        fillColor (Color (((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, (float)a));
    }

    void rrect (double x, double y, double w, double h, double r)
    {
        beginPath ();
        roundedRect ((float)x, (float)y, (float)w, (float)h, (float)r);
        fill ();
    }

    void frect (double x, double y, double w, double h)
    {
        beginPath ();
        rect ((float)x, (float)y, (float)w, (float)h);
        fill ();
    }

    // align: 0 left, 1 right, 2 centre. y is the baseline, as in cairo.
    void text_ (double x, double y, const char *s, double size, unsigned rgb, int align = 0)
    {
        fontSize ((float)(size * FS));
        col (rgb);
        textAlign (align == 0 ? (ALIGN_LEFT | ALIGN_BASELINE) : align == 1 ? (ALIGN_RIGHT | ALIGN_BASELINE) : (ALIGN_CENTER | ALIGN_BASELINE));
        text ((float)x, (float)y, s, nullptr);
    }

    float text_width (const char *s, double size)
    {
        fontSize ((float)(size * FS));
        DGL_NAMESPACE::Rectangle<float> bb;   // (windows.h, pulled in by scl.h, has a function Rectangle too)
        return textBounds (0.f, 0.f, s, nullptr, bb);
    }

    void onNanoDisplay () override
    {
        fontFaceId (fFont);
        char b [256];
        col (0x14161b); frect (0, 0, W, H);

        // Header
        text_ (14, 29, "ScalaTuner", 22, 0xe8ecf4);
        double credit_x = 14 + text_width ("ScalaTuner", 22) + 4;   // "tjingboem productions" in grey after the title
        text_ (credit_x, 29, "tjingboem productions", 10.5, 0x8c8c8c);
        double credit_end = credit_x + text_width ("tjingboem productions", 10.5);
        int cur = currentIndex ();
        {
            double period = fScl.oct [fScl.n - 1];
            snprintf (b, sizeof (b), "%s   %d notes, period %.2f cents%s", (fLib.index_of (fScaleName) < 0 && fSclOk ? fScaleName : fLib.name_at (cur)).c_str (), fScl.n,
                      period * 1200.0, fSclOk ? (fLib.index_of (fScaleName) < 0 ? "   (kept in the project)" : "") : "   (unreadable, using 12-TET)");
            text_ ((credit_end + 14 + TAB_X - 14) / 2, 28, b, 13, fSclOk ? 0x9fd8ff : 0xff8a7a, 2);
        }

        // ---- scale browser
        col (0x1d2027); rrect (LX, LY, LW, LH, 6);
        col (fSearchFocus ? 0x2c3340 : 0x242830); rrect (LX + 6, LY + 6, LW - 12, SEARCH_H - 4, 4);
        if (fFilter.empty () && !fSearchFocus) text_ (LX + 14, LY + 24, "type to search scales", 13, 0x6c7380);
        else text_ (LX + 14, LY + 24, (fFilter + (fSearchFocus ? "|" : "")).c_str (), 13, 0xe8ecf4);
        snprintf (b, sizeof (b), "%d", (int)fShown.size ());
        text_ (LX + LW - 14, LY + 24, b, 11, 0x6c7380, 1);

        int rows = visibleRows ();
        int ry0 = LY + SEARCH_H + 6;
        save ();
        scissor (LX, ry0, LW - 10, rows * ROW_H);
        for (int r = 0; r < rows; r++)
        {
            int k = fScroll + r;
            if (k >= (int)fShown.size ()) break;
            int idx = fShown [k];
            int y = ry0 + r * ROW_H;
            if (idx == cur) { col (0x2a6fa8); rrect (LX + 4, y, LW - 20, ROW_H - 2, 4); }
            text_ (LX + 12, y + 16, fLib.name_at (idx).c_str (), 13, idx == cur ? 0xffffff : 0xc4cad6);
        }
        resetScissor ();
        restore ();
        if ((int)fShown.size () > rows)   // scrollbar
        {
            double th = (double)rows / fShown.size ();
            double ty = (double)fScroll / fShown.size ();
            int sbh = rows * ROW_H;
            col (0x2a2e37); rrect (LX + LW - 9, ry0, 5, sbh, 2);
            col (0x5a6578); rrect (LX + LW - 9, ry0 + ty * sbh, 5, std::max (16.0, th * sbh), 2);
        }

        // ---- page tabs
        for (int t = 0; t < 2; t++)
        {
            int x = TAB_X + t * (TAB_W + 8);
            col (t == fPage ? 0x2a6fa8 : 0x2a2e37); rrect (x, TAB_Y, TAB_W, TAB_H, 5);
            text_ (x + TAB_W / 2, TAB_Y + 18, t ? "Settings" : "Main", 13, t == fPage ? 0xffffff : 0xa8b0c0, 2);
        }

        if (fPage == 1) { drawSettings (); return; }

        // ---- grid strip (one period)
        double period = fScl.oct [fScl.n - 1];
        int sy = 52, sh = 92;
        col (0x1d2027); rrect (RX, sy - 6, RW, sh + 8, 6);
        text_ (RX + 10, sy + 10, "GRID  (one period, root at left)", 11, 0x6c7380);
        int gx = RX + 14, gw = RW - 28, gy = sy + 22;
        col (0x2a2e37); frect (gx, gy + 38, gw, 1);
        int hover_i = -1;
        for (int i = 0; i < fScl.n; i++)
        {
            double pos = i == 0 ? 0 : fScl.oct [i - 1] / period;
            double x = gx + pos * gw;
            if (hover_i < 0 && fMouseX >= x - 5 && fMouseX <= x + 5 && fMouseY >= gy && fMouseY <= gy + 70)
                hover_i = i;
            col (0x7fb0d8); frect (x - 0.5, gy + 20, 1.5, 36);
            if (fScl.n <= 24 && i > 0)
            {
                snprintf (b, sizeof (b), "%d", i);
                text_ (x, gy + 68, b, 9, 0x6c7380, 2);
            }
        }
        col (0xe8ecf4); frect (gx + gw - 0.5, gy + 20, 1.5, 36);   // period = next 1/1
        if (hover_i >= 0)
        {
            double cents = hover_i == 0 ? 0.0 : fScl.oct [hover_i - 1] * 1200.0;
            if (hover_i == 0) snprintf (b, sizeof (b), "1/1 (root)");
            else snprintf (b, sizeof (b), "deg %d  \xc2\xb7  %.1f c", hover_i, cents);
            text_ (RX + RW - 10, sy + 10, b, 11, 0xe8ecf4, 1);
        }
        double tune = fVal [P_TUNE];
        double rootlog = ((int)lrint (fVal [P_ROOT]) - 69) / 12.0;
        static const unsigned chcol [2] = { 0x5cc8ff, 0xffb35c };
        for (int c = 0; c < 2; c++)
        {
            double f = fVal [P_OUT_FREQ_L + 3 * c];
            if (f <= 0) continue;
            double lg = log2 (f / tune) - rootlog;           // relative to 1/1
            double fr = lg / period;
            fr -= floor (fr);
            double x = gx + fr * gw;
            col (chcol [c]); frect (x - 1.5, gy + 6 + c * 4, 3, 56 - c * 4);
            text_ (x, gy + 4, c ? "R" : "L", 10, chcol [c], 2);
        }

        // ---- meters
        int my = 160;
        col (0x1d2027); rrect (RX, my, RW, 64, 6);
        for (int c = 0; c < 2; c++)
        {
            int y = my + 8 + c * 28;
            text_ (RX + 12, y + 14, c ? "R" : "L", 13, chcol [c]);
            const bool voiced = fVal [P_OUT_FREQ_L + 3 * c] > 0;
            char nn [16];
            if (voiced) note_name ((int)lrintf (fVal [P_OUT_NOTE_L + 3 * c]), nn, sizeof (nn)); else snprintf (nn, sizeof (nn), "-");
            text_ (RX + 34, y + 14, nn, 14, 0xe8ecf4);
            double err = voiced ? fVal [P_OUT_ERR_L + 3 * c] * 100.0 : 0.0;   // cents
            if (voiced) snprintf (b, sizeof (b), "%+.0f c", err); else b [0] = 0;
            text_ (RX + 84, y + 14, b, 12, 0x9aa3b4);
            int mx = RX + 140, mw = RW - 140 - 16;
            col (0x2a2e37); rrect (mx, y + 3, mw, 12, 3);
            col (0x4a5262); frect (mx + mw / 2 - 0.5, y + 1, 1.5, 16);
            if (voiced)
            {
                double e = std::max (-100.0, std::min (100.0, err)) / 100.0;
                col (chcol [c]);
                double x0 = mx + mw / 2, x1 = x0 + e * mw / 2;
                frect (std::min (x0, x1), y + 4, fabs (x1 - x0) + 1, 10);
            }
        }

        // ---- sliders
        col (0x1d2027); rrect (RX, 222, RW, 212, 6);
        drawSliders (0);

        // ---- mode buttons
        int by = 410, bw = 86;
        text_ (RX + 12, by + 16, "Mode", 13, 0xc4cad6);
        int mode = (int)lrintf (fVal [P_MODE]);
        static const char *mn [3] = { "Auto", "MIDI", "Manual" };
        for (int i = 0; i < 3; i++)
        {
            int x = SL_X + i * (bw + 6);
            col (i == mode ? 0x2a6fa8 : 0x2a2e37); rrect (x, by, bw, 24, 5);
            text_ (x + bw / 2, by + 17, mn [i], 13, i == mode ? 0xffffff : 0xa8b0c0, 2);
        }
    }

    void drawSliders (int page)
    {
        for (int i = 0; i < NSL; i++)
        {
            const Slider &s = sliders [i];
            if (s.page != page) continue;
            double v = fVal [s.param];
            text_ (RX + 12, s.y + 9, param_info [s.param].name, 13, 0xc4cad6);
            col (0x2a2e37); rrect (SL_X, s.y, SL_W, SL_H, 4);
            double n = slider_norm (s, v);
            col (fDrag == i ? 0x7fd6ff : 0x4aa8e0); rrect (SL_X, s.y, std::max (6.0, n * SL_W), SL_H, 4);
            text_ (RX + RW - 12, s.y + 9, paramText (s.param, v).c_str (), 12, 0xe8ecf4, 1);
        }
    }

    void drawSettings ()
    {
        char b [256];
        col (0x1d2027); rrect (RX, 52, RW, 200, 6);
        text_ (RX + 12, 69, "PITCH DETECTION", 11, 0x6c7380);
        drawSliders (1);
        col (0x1d2027); rrect (RX, 262, RW, 174, 6);
        snprintf (b, sizeof (b), "SCALE FOLDERS   %d files", fLib.count ());
        text_ (RX + 12, 284, b, 11, 0x6c7380);
        for (size_t i = 0; i < fLib.dirs.size () && i < 4; i++)
        {
            int y = 294 + (int)i * 24;
            std::string d = fLib.dirs [i];
            if (d.size () > 38) d = "..." + d.substr (d.size () - 35);
            const bool removable = isRemovable (i);
            text_ (RX + 12, y + 16, d.c_str (), 12, 0xe8ecf4);
            int cnt = i < fLib.dir_counts.size () ? fLib.dir_counts [i] : 0;
            if (cnt >= 0) snprintf (b, sizeof (b), "%d files", cnt); else snprintf (b, sizeof (b), "not found");
            text_ (RX + RW - (removable ? 42 : 16), y + 16, b, 12, cnt >= 0 ? 0x9fd8ff : 0xff8a7a, 1);
            if (removable)
            {
                col (0x2a2e37); rrect (RX + RW - 34, y + 2, 22, 20, 4);
                text_ (RX + RW - 23, y + 17, "x", 13, 0xc4cad6, 2);
            }
        }
        col (fPathFocus ? 0x2c3340 : 0x242830); rrect (RX + 12, 398, RW - 24, 26, 4);
        if (fPathBuf.empty () && !fPathFocus) text_ (RX + 22, 416, "add folder: type or paste path, Return", 13, 0x6c7380);
        else
        {
            std::string t = fPathBuf;
            if (t.size () > 50) t = "..." + t.substr (t.size () - 47);
            text_ (RX + 22, 416, (t + (fPathFocus ? "|" : "")).c_str (), 12.5, 0xe8ecf4);
        }
        if (!fMsg.empty () && now_ms () < fMsgUntil) text_ (RX + 12, 434, fMsg.c_str (), 11, 0xff8a7a);
    }

    // a folder from the settings file (not from SCALATUNER_SCALES) can be removed
    bool isRemovable (size_t i) const
    {
        for (auto &c : fLib.cfg_dirs) if (c == fLib.dirs [i]) return true;
        return false;
    }

    // ---------------------------------------------------------------- input

    int sliderAt (double x, double y) const
    {
        for (int i = 0; i < NSL; i++)
            if (sliders [i].page == fPage && y >= sliders [i].y - 8 && y <= sliders [i].y + SL_H + 8 && x >= RX && x <= RX + RW) return i;
        return -1;
    }

    void sendParam (int id, double v)   // one complete change (scroll, double-click, buttons)
    {
        const ParamInfo &pi = param_info [id];
        v = std::max ((double)pi.min, std::min ((double)pi.max, v));
        if (pi.stepped) v = lrint (v);
        fVal [id] = (float)v;
        editParameter (id, true);
        setParameterValue (id, (float)v);
        editParameter (id, false);
    }

    // Normal drag: the value follows the pointer. With Shift held: fine adjustment,
    // the pointer moves the value ten times slower, starting from where it was.
    void setSliderFromX (int i, double x, bool shift)
    {
        const Slider &s = sliders [i];
        if (shift != fDragFine)
        {
            fDragFine = shift;
            fDragX0 = x;
            fDragN0 = slider_norm (s, fVal [s.param]);
        }
        double n = shift ? fDragN0 + (x - fDragX0) / SL_W * 0.1 : (x - SL_X) / SL_W;
        double v = slider_value (s, n);
        if (param_info [s.param].stepped) v = lrint (v);
        fVal [s.param] = (float)v;
        setParameterValue (s.param, (float)v);
    }

    bool onMouse (const MouseEvent &ev) override
    {
        const double x = ev.pos.getX (), y = ev.pos.getY ();
        if (ev.button != 1) return false;
        if (!ev.press)
        {
            if (fDrag >= 0) editParameter (sliders [fDrag].param, false);
            fDrag = -1;
            fDraggingScroll = false;
            return true;
        }

        const int rows = visibleRows ();
        const int ry0 = LY + SEARCH_H + 6;
        const int maxs = std::max (0, (int)fShown.size () - rows);
        const bool in_list = x >= LX && x < LX + LW && y >= LY && y < LY + LH;
        const bool shift = (ev.mod & kModifierShift) != 0;

        if (y >= TAB_Y && y < TAB_Y + TAB_H)
            for (int t = 0; t < 2; t++)
            {
                int tx = TAB_X + t * (TAB_W + 8);
                if (x >= tx && x < tx + TAB_W) { fPage = t; fDrag = -1; return true; }
            }

        if (in_list)
        {
            if (y < ry0) { fSearchFocus = true; fPathFocus = false; }
            else if (x > LX + LW - 16 && (int)fShown.size () > rows)
            {
                fDraggingScroll = true;
                double f = (double)(y - ry0) / (rows * ROW_H);
                fScroll = std::max (0, std::min (maxs, (int)(f * fShown.size () - rows / 2)));
            }
            else
            {
                int k = fScroll + (int)((y - ry0) / ROW_H);
                if (k >= 0 && k < (int)fShown.size ()) chooseScale (fShown [k]);
                fSearchFocus = false;
            }
            return true;
        }

        if (fPage == 1)
        {
            for (size_t i = 0; i < fLib.dirs.size () && i < 4; i++)   // folder remove buttons
            {
                int ry = 294 + (int)i * 24;
                if (x >= RX + RW - 34 && x < RX + RW - 12 && y >= ry + 2 && y < ry + 22)
                    for (size_t c = 0; c < fLib.cfg_dirs.size (); c++)
                        if (fLib.cfg_dirs [c] == fLib.dirs [i])
                        {
                            fLib.remove_dir ((int)c);
                            foldersChanged ();
                            return true;
                        }
            }
            if (x >= RX + 12 && x < RX + RW - 12 && y >= 398 && y < 424)
            {
                fPathFocus = true;
                fSearchFocus = false;
                return true;
            }
            fPathFocus = false;
        }

        int i = sliderAt (x, y);
        if (i >= 0)
        {
            long t = now_ms ();
            const Slider &s = sliders [i];
            if (fLastClickSlider == i && t - fLastClickMs < 350)   // double-click: back to the default
            {
                sendParam (s.param, param_info [s.param].def);
                fLastClickSlider = -1;
                return true;
            }
            fLastClickSlider = i;
            fLastClickMs = t;
            fDrag = i;
            fDragFine = !shift;   // forces a re-anchor in setSliderFromX
            editParameter (s.param, true);
            setSliderFromX (i, x, shift);
            return true;
        }
        const int by = 410, bw = 86;   // mode buttons
        if (fPage == 0 && y >= by && y < by + 24)
            for (int m = 0; m < 3; m++)
            {
                int bx = SL_X + m * (bw + 6);
                if (x >= bx && x < bx + bw) sendParam (P_MODE, m);
            }
        fSearchFocus = false;
        return true;
    }

    bool onMotion (const MotionEvent &ev) override
    {
        fMouseX = ev.pos.getX ();
        fMouseY = ev.pos.getY ();
        if (fDrag >= 0) { setSliderFromX (fDrag, fMouseX, (ev.mod & kModifierShift) != 0); return true; }
        if (fDraggingScroll)
        {
            int rows = visibleRows ();
            int ry0 = LY + SEARCH_H + 6;
            int maxs = std::max (0, (int)fShown.size () - rows);
            double f = (fMouseY - ry0) / (rows * ROW_H);
            fScroll = std::max (0, std::min (maxs, (int)(f * fShown.size () - rows / 2)));
            return true;
        }
        return false;
    }

    bool onScroll (const ScrollEvent &ev) override
    {
        const double x = ev.pos.getX (), y = ev.pos.getY ();
        const int dir = ev.delta.getY () > 0 ? -1 : 1;   // up = -1 (as the old button 4)
        const int rows = visibleRows ();
        const int maxs = std::max (0, (int)fShown.size () - rows);
        if (x >= LX && x < LX + LW && y >= LY && y < LY + LH)
        {
            fScroll = std::max (0, std::min (maxs, fScroll + dir * 3));
            return true;
        }
        int i = sliderAt (x, y);
        if (i >= 0)
        {
            const Slider &s = sliders [i];
            double n = slider_norm (s, fVal [s.param]) - dir * ((ev.mod & kModifierShift) ? 0.003 : 0.02);
            double v = slider_value (s, n);
            if (param_info [s.param].stepped) v = lrint (fVal [s.param]) - dir;   // stepped: one step per notch
            sendParam (s.param, v);
            return true;
        }
        return false;
    }

    // The folder list changed (add / remove): the settings file is saved; tell the plug-in to read it.
    void foldersChanged ()
    {
        char b [32];
        snprintf (b, sizeof (b), "%d", ++fRescanCount);
        setState ("rescan", b);
        // keep the chosen scale by name; if its file is gone it shows as 12-TET
        rebuildList ();
        scrollToSelected ();
        loadScl ();
    }

    bool onKeyboard (const KeyboardEvent &ev) override
    {
        if (!ev.press) return false;
        const bool ctrl = (ev.mod & kModifierControl) != 0;

        // Up/Down (and Page Up/Down, Home/End) step through the scales shown.
        if (!fPathFocus && (ev.key == kKeyUp || ev.key == kKeyDown || ev.key == kKeyPageUp || ev.key == kKeyPageDown ||
                            ev.key == kKeyHome || ev.key == kKeyEnd) && !fShown.empty ())
        {
            int rows = visibleRows ();
            int cur = currentIndex ();
            int pos = -1;
            for (size_t i = 0; i < fShown.size (); i++)
                if (fShown [i] == cur) { pos = (int)i; break; }
            int np;
            if (ev.key == kKeyHome) np = 0;
            else if (ev.key == kKeyEnd) np = (int)fShown.size () - 1;
            else
            {
                int step = ev.key == kKeyUp ? -1 : ev.key == kKeyDown ? 1 : ev.key == kKeyPageUp ? -rows : rows;
                if (pos < 0) np = step < 0 ? (int)fShown.size () - 1 : 0;   // current scale is filtered out
                else np = pos + step;
            }
            np = std::max (0, std::min ((int)fShown.size () - 1, np));
            if (np != pos) chooseScale (fShown [np]);
            if (np < fScroll) fScroll = np;
            else if (np >= fScroll + rows) fScroll = np - rows + 1;
            rebuildList ();
            return true;
        }
        if (fPathFocus)
        {
            if (ev.key == kKeyBackspace) pop_utf8 (fPathBuf);
            else if (ev.key == kKeyEscape) { fPathBuf.clear (); fPathFocus = false; }
            else if (ev.key == '\r' || ev.key == '\n')
            {
                std::string err;
                if (fLib.add_dir (fPathBuf, &err)) { fPathBuf.clear (); fMsg.clear (); foldersChanged (); }
                else { fMsg = err; fMsgUntil = now_ms () + 4000; }
            }
            else if (ctrl && (ev.key == 'v' || ev.key == 'V' || ev.key == 22)) paste (fPathBuf);
            else return false;
            return true;
        }
        if (!fSearchFocus) return false;
        if (ev.key == kKeyBackspace) pop_utf8 (fFilter);
        else if (ev.key == kKeyEscape) { fFilter.clear (); fSearchFocus = false; }
        else if (ev.key == '\r' || ev.key == '\n') { if (fShown.size () == 1) chooseScale (fShown [0]); return true; }
        else if (ctrl && (ev.key == 'v' || ev.key == 'V' || ev.key == 22)) paste (fFilter);
        else return false;
        fScroll = 0;
        rebuildList ();
        return true;
    }

    bool onCharacterInput (const CharacterInputEvent &ev) override
    {
        if (ev.mod & (kModifierControl | kModifierAlt | kModifierSuper)) return false;
        if (ev.character < 32 || ev.character == 127 || (ev.character >= 0xE000 && ev.character < 0xF900)) return false;
        if (fPathFocus) { fPathBuf += ev.string; return true; }
        if (fSearchFocus)
        {
            fFilter += ev.string;
            fScroll = 0;
            rebuildList ();
            return true;
        }
        return false;
    }

    void paste (std::string &dst)
    {
        size_t n = 0;
        const void *d = getClipboard (n);
        if (!d) return;
        const char *c = (const char *)d;
        for (size_t k = 0; k < n; k++)
            if ((unsigned char)c [k] >= 32 && c [k] != 127) dst.push_back (c [k]);
    }

    // ---------------------------------------------------------------- data

    float fVal [P_COUNT];
    FontId fFont = -1;

    ScaleLibrary fLib;
    std::string  fScaleName = "12-TET";
    std::string  fDataText;            // [PROJECT-SCALE] "<name>\n<.scl text>" as the plug-in has it
    int          fProjectCheck = 0;    // [PROJECT-SCALES] frames since the project folder was last looked at
    int          fUpgradeWait = 90;    // frames until a scale of an older project is stored in it
    Scl          fScl;
    bool         fSclOk = true;

    std::string      fFilter;
    std::vector<int> fShown;
    int  fScroll = 0;
    bool fSearchFocus = false;
    bool fDraggingScroll = false;

    int    fDrag = -1;
    int    fLastClickSlider = -1;
    long   fLastClickMs = 0;
    int    fPage = 0;
    bool   fPathFocus = false;
    bool   fDragFine = false;
    double fDragX0 = 0, fDragN0 = 0;
    std::string fPathBuf, fMsg;
    long   fMsgUntil = 0;
    double fMouseX = 0, fMouseY = 0;
    int    fRescanCount = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScalaTunerUI)
};

UI *createUI () { return new ScalaTunerUI (); }

END_NAMESPACE_DISTRHO
