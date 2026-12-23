// ScalaTuner - [PROJECT-SCALES] the chosen scale is also kept as a file in <project>/Scales (23 Dec 2026, his idea:
// "for saving they can have the same folder called Scales", shared with ReaMicro's ReaMicro Scale Picker).
// Copyright (C) 2026 tjingboem productions. GPL v3 or later, like the rest of ScalaTuner.
//
// The scale itself already travels inside the project (state "scaleData"). The folder is for choosing: on another
// computer the scales of the project are in the list without copying any scale folder there.
//   - The patched DPF CLAP wrapper (port/dpf-patch) passes every state value through stateFilter() below, with the
//     CLAP host, so ScalaTuner can ask REAPER which project it is in.
//   - When a scale is chosen in the window (mode 1) and when the project is saved (mode 2), the scale is written
//     to <project>/Scales/<name>.scl, unless a file there already holds the same scale. A different scale with
//     the same name gets "<name> (2).scl". Nothing is written while the project has never been saved; the first
//     save does it.
//   - Every value that passes (loading, choosing, saving) tells which project folder is in use; the plug-in and
//     the window add <project>/Scales to their list (after the other folders; a name already in the list is not
//     listed twice). With projects open in two tabs, the list follows the project that last loaded or saved.
// Outside REAPER (no "cockos.reaper_extension") nothing happens.
#pragma once
#include "src/clap/host.h"   // clap_host_t, from DPF's distrho/ include folder
#include "scl.h"
#include "scale_library.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>

namespace project_scales {

namespace fs = std::filesystem;

inline std::mutex  g_mtx;
inline std::string g_dir;    // <project>/Scales of the project last seen, "" = none

inline std::string current ()
{
    std::lock_guard<std::mutex> lk (g_mtx);
    return g_dir;
}

struct ReaperInfo {   // the head of reaper_plugin_info_t (REAPER SDK, reaper_plugin.h)
    int   caller_version;
    void* hwnd_main;
    int   (*Register) (const char* name, void* infostruct);
    void* (*GetFunc) (const char* name);
};

// The folder of the .RPP this instance belongs to; empty when unknown or never saved (as in ReaSamp).
inline std::string projectFolder (const void* hostPtr)
{
    const clap_host_t* host = static_cast<const clap_host_t*> (hostPtr);
    if (host == nullptr || host->get_extension == nullptr) return {};
    const ReaperInfo* rpi = static_cast<const ReaperInfo*> (host->get_extension (host, "cockos.reaper_extension"));
    if (rpi == nullptr || rpi->GetFunc == nullptr) return {};
    typedef void* (*CtxFn) (const clap_host_t*, int);
    typedef void* (*EnumFn) (int, char*, int);
    CtxFn  ctx = reinterpret_cast<CtxFn> (rpi->GetFunc ("clap_get_reaper_context"));
    EnumFn en  = reinterpret_cast<EnumFn> (rpi->GetFunc ("EnumProjects"));
    if (en == nullptr) return {};
    void* proj = ctx ? ctx (host, 3) : nullptr;
    char fn [4096] = {};
    bool found = false;
    if (proj != nullptr)
        for (int i = 0; i < 1000; ++i)
        {
            fn [0] = 0;
            void* p = en (i, fn, (int)sizeof (fn));
            if (p == nullptr) break;
            if (p == proj) { found = true; break; }
        }
    if (!found) { fn [0] = 0; en (-1, fn, (int)sizeof (fn)); }
    if (fn [0] == 0) return {};
    std::error_code ec;
    fs::path dir = fs::u8path (fn).parent_path ();
    if (dir.empty () || !fs::is_directory (dir, ec)) return {};
    return dir.u8string ();
}

inline bool sameScale (const Scl& a, const Scl& b)
{
    if (a.n != b.n) return false;
    for (int i = 0; i < a.n; i++) if (std::fabs (a.oct [i] - b.oct [i]) * 1200.0 > 1e-6) return false;
    return true;
}

// Writes "<name>\n<.scl text>" into dir as <name>.scl (or "<name> (k).scl"), unless a file there holds the same scale.
inline void keep (const fs::path& dir, const std::string& data)
{
    size_t nl = data.find ('\n');
    if (nl == std::string::npos || nl == 0) return;
    const std::string name = data.substr (0, nl), body = data.substr (nl + 1);
    if (name == "12-TET" || name.find_first_of ("/\\") != std::string::npos) return;
    Scl* want = new Scl;
    Scl* have = new Scl;
    if (scl_parse_text (body.c_str (), want))
    {
        std::error_code ec;
        fs::create_directories (dir, ec);
        for (int k = 1; k < 100; k++)
        {
            fs::path f = dir / fs::u8path (k == 1 ? name + ".scl" : name + " (" + std::to_string (k) + ").scl");
            if (fs::exists (f, ec))
            {
                if (scl_load (f.string ().c_str (), have) && sameScale (*want, *have)) break;
                continue;
            }
            // The file of the scale folders when it holds this scale (byte for byte, as ReaMicro's picker copies it,
            // so the two tools find each other's copy), else the scale as written in the project.
            std::string text;
            {
                ScaleLibrary lib;
                lib.load_settings ();
                lib.scan ();
                int idx = lib.index_of (name);
                if (idx > 0 && scl_load (lib.paths [idx - 1].c_str (), have) && sameScale (*want, *have))
                    if (FILE* in = fopen (fs::u8path (lib.paths [idx - 1]).string ().c_str (), "rb"))
                    {
                        char buf [8192];
                        size_t got;
                        while ((got = fread (buf, 1, sizeof (buf), in)) > 0) text.append (buf, got);
                        fclose (in);
                    }
            }
            if (text.empty ()) text = "! " + f.filename ().u8string () + "\n! kept in the project by ScalaTuner\n!\n" + body;
            if (FILE* out = fopen (f.string ().c_str (), "wb"))
            {
                fwrite (text.data (), 1, text.size (), out);
                fclose (out);
            }
            break;
        }
    }
    delete want;
    delete have;
}

// The filter the patched DPF CLAP wrapper calls for every state value. It never changes a value.
inline bool stateFilter (const void* host, const char* key, const char* value, int mode, char*, size_t)
{
    if (key == nullptr || value == nullptr) return false;
    if (strcmp (key, "scale") != 0 && strcmp (key, "scaleData") != 0) return false;
    const std::string proj = projectFolder (host);
    if (proj.empty ()) return false;
    const fs::path dir = fs::u8path (proj) / "Scales";
    if (!strcmp (key, "scaleData") && (mode == 1 || mode == 2) && *value) keep (dir, value);
    std::error_code ec;
    const std::string d = fs::is_directory (dir, ec) ? dir.u8string () : std::string ();
    std::lock_guard<std::mutex> lk (g_mtx);
    g_dir = d;
    return false;
}

} // namespace project_scales
