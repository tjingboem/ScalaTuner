// ScalaTuner (DPF version) - the list of Scala (.scl) scales found in the scale folders.
// Copyright (C) 2026 tjingboem productions. GPL v3 or later, like the rest of ScalaTuner.
//
// Used by the plug-in (to load the chosen scale) and by the window (to show the list).
// Both build their own copy: it is only a directory listing, cheap even for 5000 files.
// Written with std::filesystem so it builds on Linux, macOS and Windows.
//
// The folder settings are one small file, shared with the older ScalaTuner (Xlib/cairo version):
//   Linux    ~/.config/scalatuner/scales_dir
//   macOS    ~/Library/Application Support/scalatuner/scales_dir
//   Windows  %APPDATA%\scalatuner\scales_dir
// SCALATUNER_SCALES (folders separated by ":" , on Windows by ";") adds folders that are not editable here.
#pragma once
#include <algorithm>
#include <filesystem>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <system_error>
#include <vector>

struct ScaleLibrary
{
    std::vector<std::string> env_dirs;    // from SCALATUNER_SCALES (not editable here)
    std::vector<std::string> cfg_dirs;    // from the settings file (editable in the window)
    std::string              project_dir; // [PROJECT-SCALES] <project>/Scales, "" = none; listed last, a name already found is skipped
    std::vector<std::string> dirs;        // all folders in use
    std::vector<int>         dir_counts;  // .scl files per folder, -1 = folder not found
    std::vector<std::string> names;       // scale names, sorted
    std::vector<std::string> paths;       // full path of each name

    static std::string home_dir ()
    {
#ifdef _WIN32
        const char *h = getenv ("USERPROFILE");
#else
        const char *h = getenv ("HOME");
#endif
        return h ? h : "";
    }

    static std::filesystem::path settings_dir ()
    {
#ifdef _WIN32
        const char *a = getenv ("APPDATA");
        return std::filesystem::u8path (a ? a : home_dir ()) / "scalatuner";
#elif defined(__APPLE__)
        return std::filesystem::u8path (home_dir ()) / "Library" / "Application Support" / "scalatuner";
#else
        return std::filesystem::u8path (home_dir ()) / ".config" / "scalatuner";
#endif
    }
    static std::filesystem::path config_file () { return settings_dir () / "scales_dir"; }

    static bool is_dir (const std::string &d)
    {
        std::error_code ec;
        return std::filesystem::is_directory (std::filesystem::u8path (d), ec);
    }

    static std::string clean_path (std::string s)
    {
        size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
        s = a == std::string::npos ? "" : s.substr (a, b - a + 1);
        if (s.size () >= 2 && s [0] == '~' && (s [1] == '/' || s [1] == '\\')) s = home_dir () + s.substr (1);
        else if (s == "~") s = home_dir ();
        while (s.size () > 1 && (s.back () == '/' || s.back () == '\\')) s.pop_back ();
        return s;
    }

    static std::string lower (std::string s)
    {
        for (auto &c : s) c = (char)tolower ((unsigned char)c);
        return s;
    }

    void load_settings ()
    {
        env_dirs.clear ();
        cfg_dirs.clear ();
#ifdef _WIN32
        const char sep = ';';
#else
        const char sep = ':';
#endif
        const char *env = getenv ("SCALATUNER_SCALES");
        if (env && *env)
        {
            std::string e = env;
            size_t pos = 0;
            while (pos <= e.size ())
            {
                size_t c = e.find (sep, pos);
                if (c == std::string::npos) c = e.size ();
                std::string d = clean_path (e.substr (pos, c - pos));
                if (!d.empty ()) env_dirs.push_back (d);
                pos = c + 1;
            }
        }
        bool seeded = false;
        if (FILE *f = fopen (config_file ().string ().c_str (), "r"))
        {
            char line [2048];
            while (fgets (line, sizeof (line), f))
            {
                std::string d = clean_path (line);
                if (d == "# seeded") seeded = true;
                if (!d.empty () && d [0] != '#') cfg_dirs.push_back (d);
            }
            fclose (f);
        }
        if (!seeded)   // first run: a standard folder becomes an ordinary, removable entry
        {
            const char *cand [] = { "/scl", "/scales", "/.scala/scl", "/Documents/scl", "/Documents/scales" };
            for (const char *c : cand)
            {
                std::string d = home_dir () + c;
                if (is_dir (d))
                {
                    if (std::find (cfg_dirs.begin (), cfg_dirs.end (), d) == cfg_dirs.end ()) cfg_dirs.push_back (d);
                    break;
                }
            }
            save_settings ();
        }
    }

    void save_settings () const
    {
        std::error_code ec;
        std::filesystem::create_directories (settings_dir (), ec);
        if (FILE *f = fopen (config_file ().string ().c_str (), "w"))
        {
            fprintf (f, "# seeded\n");
            for (auto &d : cfg_dirs) fprintf (f, "%s\n", d.c_str ());
            fclose (f);
        }
    }

    static bool has_scl_extension (const std::string &name)
    {
        return name.size () > 4 && lower (name.substr (name.size () - 4)) == ".scl";
    }

    void scan ()
    {
        namespace fs = std::filesystem;
        std::vector<std::string> ds;
        auto add = [&] (const std::string &d) {
            if (!d.empty () && std::find (ds.begin (), ds.end (), d) == ds.end ()) ds.push_back (d);
        };
        for (auto &d : env_dirs) add (d);
        for (auto &d : cfg_dirs) add (d);
        const size_t nOther = ds.size ();
        add (project_dir);

        struct E { std::string name, path; };
        std::vector<E> all;
        std::vector<int> counts;
        for (size_t di = 0; di < ds.size (); di++)
        {
            const std::string &dir = ds [di];
            const bool isProject = di >= nOther;   // [PROJECT-SCALES]
            int cnt = 0;
            std::error_code ec;
            fs::directory_iterator it (fs::u8path (dir), ec), end;
            if (ec) { counts.push_back (-1); continue; }
            for (; it != end; it.increment (ec))
            {
                if (ec) break;
                std::string fn = it->path ().filename ().u8string ();
                if (has_scl_extension (fn))
                {
                    std::string nm = fn.substr (0, fn.size () - 4);
                    cnt++;
                    if (isProject)   // the same name in another folder: listed once (the other folder's file)
                    {
                        bool dup = false;
                        for (size_t k = 0; k < all.size () && !dup; k++) dup = all [k].name == nm;
                        if (dup) continue;
                    }
                    all.push_back ({ nm, dir + "/" + fn });
                }
            }
            counts.push_back (cnt);
        }
        std::sort (all.begin (), all.end (), [] (const E &a, const E &b) {
            std::string la = lower (a.name), lb = lower (b.name);
            if (la != lb) return la < lb;
            if (a.name != b.name) return a.name < b.name;
            return a.path < b.path;
        });
        dirs = ds;
        dir_counts = counts;
        names.clear ();
        paths.clear ();
        for (auto &e : all) { names.push_back (e.name); paths.push_back (e.path); }
    }

    bool add_dir (const std::string &raw, std::string *err)
    {
        std::string d = clean_path (raw);
        if (d.empty ()) { *err = "empty path"; return false; }
        if (!is_dir (d)) { *err = "not a folder"; return false; }
        for (auto &x : cfg_dirs) if (x == d) { *err = "already added"; return false; }
        cfg_dirs.push_back (d);
        save_settings ();
        scan ();
        return true;
    }

    void remove_dir (int i)
    {
        if (i < 0 || i >= (int)cfg_dirs.size ()) return;
        cfg_dirs.erase (cfg_dirs.begin () + i);
        save_settings ();
        scan ();
    }

    int count () const { return (int)names.size (); }

    // 0 = 12-TET (no file), 1.. = names [i - 1]; -1 if the name is unknown.
    int index_of (const std::string &name) const
    {
        if (name.empty () || name == "12-TET") return 0;
        for (size_t i = 0; i < names.size (); i++) if (names [i] == name) return (int)i + 1;
        return -1;
    }
    std::string name_at (int idx) const { return idx <= 0 || idx > (int)names.size () ? "12-TET" : names [idx - 1]; }
};
