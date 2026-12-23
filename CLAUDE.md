# ScalaTuner — working notes

See `README.md` for what the plugin is. This file is the dated history of changes, same convention as the other repos in this family (ReaAC, ReaCat, ReaMaskM, ...).


## The old ScalaTuner removed — 23 Dec 2026 (his word: "remove the old ScalaTuner")
The first plug-in (`src/plugin.cc`, `src/gui.cc`, `src/plugin.h`, the Makefile, the CLAP headers in `include/`) is gone from the repo; the last version is in git (79c75e2, with the #55 scale-in-project change). Only ScalaTuner DPF (`port/`) is left. The pitch core in `src/` (retuner, resampler, scl.h) stays, the DPF build uses it. His installed `~/.clap/ScalaTuner.clap` was moved to `retired/` (git-ignored), so a project that still holds the old plug-in shows it missing: replace it with ScalaTuner DPF and choose the scale again. The notes below about "the old version" are history.

## Renamed: ScalaTuner DPF is now ScalaTuner — 23 Dec 2026 (his word: "We should call it ScalaTuner from now on")
Name and label "ScalaTuner", CMake target and file `ScalaTuner.clap`, Actions artifacts `ScalaTuner-linux/-macos/-windows`. The CLAP ID stays `org.tjingboem.scalatuner.dpf` (and the URI), so projects made with "ScalaTuner DPF" find the plug-in. Where the notes below say ScalaTuner DPF / ScalaTunerDPF.clap, read ScalaTuner / ScalaTuner.clap.
## Grid stripe hover: cents from root — 18 November 2026, committed and pushed (362abfb)

tjingboem asked how to see more information about where a division stripe sits, relatively speaking. First tried replacing the stripe's plain degree-number label with its cents value, but tjingboem stopped that and clarified: keep the degree number exactly as it was, and show the extra information on HOVER instead.

Built in `src/gui.cc`:
- `struct Gui` gained `mouse_x, mouse_y` (zero-initialized by `new Gui()`'s value-init, no explicit init needed), updated on every `MotionNotify` in `on_motion()` (previously it only used the event's `x`/`y` transiently for slider/scroll dragging, never stored the pointer position).
- The grid-strip draw loop in `draw()` now also hit-tests the stored mouse position against each stripe's `x` (±5px) and the stripe's vertical extent (`gy` to `gy+70`); when hovering, a small readout is drawn at the top-right of the grid panel: "deg N · C.C c" (cents from root, `scl.oct[i-1]*1200.0`) for any stripe, or "1/1 (root)" for the first one. No background box, just text — consistent with the rest of the GUI's plain readouts (the pitch-error meters etc.).
- The GUI redraws continuously via the existing 33ms CLAP timer (`gui_on_timer`), so the hover readout updates live with no extra redraw plumbing needed.

`docs/ScalaTuner.md` updated with one sentence under "The grid strip"; `docs/ScalaTuner.odt` was NOT rebuilt from it — that file was hand-edited to add real screenshots and spectrograms (commit `2396a97`, "edited by hand"), and `tools/make_manual.py`'s automated pipeline has no way to re-embed those images, so rebuilding it from the `.md` would have silently discarded them. Caught before committing (a first rebuild attempt shrank the `.odt` from ~998KB to ~16KB); reverted. The illustrated manual still needs a human hand to add this one sentence, same as its images were added.

## DPF version, step 1 (Linux, next to the old one) — 28 November 2026, NOT committed

Corrections #48. `port/` holds a DPF (NanoVG) version of ScalaTuner, built to be compared by eye with the Xlib/cairo window. The old plug-in in `src/` + `Makefile` is untouched.
- Files: `port/CMakeLists.txt` (CLAP only for now; DPF from `port/dpf` if present, else `../../SpectralTransfer/dpf`), `port/src/ScalaTunerPlugin.cpp` (audio, a port of `plugin.cc` process()), `port/src/ScalaTunerUI.cpp` (window, a port of `gui.cc`, same coordinates and colours), `port/src/scale_library.h` (folders, settings file, scan; used by both plug-in and window), `port/src/params.h`, `port/src/DistrhoPluginInfo.h`. The pitch core (`src/retuner.cc`, `resampler*.cc`, `scl.h`) is used unchanged.
- Own name and ID ("ScalaTuner DPF", `org.tjingboem.scalatuner.dpf`, file `ScalaTunerDPF.clap`) so both can be installed. Build: `cmake <repo>/port -DCMAKE_BUILD_TYPE=Release` in a scratch dir, then `cmake --build .`; copy `bin/ScalaTunerDPF.clap` to `~/.clap/`.
- Differences from the old plug-in: the chosen scale is a STATE `"scale"` (the .scl name), not an automatable parameter (5400 steps are useless for automation); `"rescan"` state = the window changed the folder list; 14 settings + 6 read-only display parameters (note, error, pitch per channel). Settings file `~/.config/scalatuner/scales_dir` is shared with the old version. Font sizes use a factor `FS = 1.12` (NanoVG size = line height, cairo = em) to tune by eye.
- Checked: compiles clean; a test host (`clap_cmp`, scratchpad) ran old and new .clap on a detuned 253 Hz sine, 2 s, 512-frame blocks: output bit-identical (max diff 0). The WINDOW has not been seen (not opened).
- Still to do: his comparison with the screenshots; then CMake for Windows/macOS (settings path, `dirent`, pthread, FFTW), Actions workflow, VST3/LV2 if wanted.

## DPF version, step 3: Windows/macOS build and Actions — 28 November 2026, NOT committed, NOT run

Made `port/` portable and added `.github/workflows/build.yml` (copied from SpectralTransfer's: Linux on a push that changes `src/` or `port/`; macOS + Windows only on a `v*` tag or by hand in the Actions tab; `[skip ci]`; artifacts 7 days; artifact names ScalaTunerDPF-linux/-macos/-windows).
- DPF is now a submodule `port/dpf` (same commit as SpectralTransfer, 4238e1c).
- `port/src/scale_library.h` uses `std::filesystem`; settings file: Linux `~/.config/scalatuner/scales_dir`, macOS `~/Library/Application Support/scalatuner/`, Windows `%APPDATA%\scalatuner\`; `SCALATUNER_SCALES` separator `:` (Windows `;`). `src/scl.h` opens UTF-8 paths through `_wfopen` on Windows. `usleep` -> `sleep_for`.
- `src/resampler-table.h` (zita-at1) now uses `std::mutex` instead of pthread (the old Makefile build still compiles; old and new plug-in output still bit-identical).
- `port/CMakeLists.txt`: Linux uses the system FFTW (libfftw3-dev); Windows and macOS build FFTW 3.3.10 from its source tarball (FetchContent, float, no threads; macOS universal arm64+x86_64 with the x86 SIMD options OFF). `Threads::Threads` instead of `-lpthread`; MSVC gets `_USE_MATH_DEFINES NOMINMAX`.
- Only the Linux build was compiled here. The Windows and macOS builds have NEVER run: expect the first CI run to show compile or link errors (MSVC, the FFTW fetch from fftw.org, the macOS FFTW CMake options). ScalaTuner is a PUBLIC repo (free Actions limits differ from his private repos), so the storage quota that blocks ReaSamp may not apply here; unknown until a run.

## First cloud builds — 29 November 2026 (Actions, run by hand), notes NOT committed (the two fixes below are pushed, with [skip ci])
- Linux only (run 46249641567): success, artifact `ScalaTunerDPF-linux` 1.1 MB. Public repo: the artifact upload worked while ReaSamp's (private) quota was still full.
- macOS + Windows (run 46249911629): both failed at Configure: FFTW 3.3.10's own CMakeLists asks for an old CMake minimum that CMake 4 refuses. Fix: `set(CMAKE_POLICY_VERSION_MINIMUM 3.5)` before `FetchContent_Declare(fftw ...)` in `port/CMakeLists.txt` (25d2011).
- Second run (46249999506): macOS built (universal arm64 + x86_64, FFTW without SIMD) and uploaded `ScalaTunerDPF-macos` 2.6 MB; Windows failed to compile: `Rectangle<float>` in `ScalaTunerUI.cpp` was ambiguous because `scl.h` includes `<windows.h>` (GDI has a function `Rectangle`). Fix: `DGL_NAMESPACE::Rectangle<float>` (5fa8caf).
- Third run (46250282811, Windows only): success. All three systems now build in the cloud: unsigned test builds, never loaded in a host on Windows or macOS (nobody has run them).
- Local note: `port/dpf` is a submodule whose own submodules (pugl) are not initialised on this machine; a local build uses `-DDPF_PATH=$HOME/Claude/SpectralTransfer/dpf`.
- Open: try the Windows and macOS builds in a host; code signing / notarisation for macOS (not done); Windows and macOS settings folders were written but never run.

## The scale is kept in the project (1 Dec 2026, his question: "why can we not save the Scala file if used by ScalaTuner in the Project?") — built in `port/` (the DPF version), compiled, state round trip checked with a test host, NOT tried in REAPER, NOT committed
New state `scaleData` (third state key; `Plugin (P_COUNT, 0, 3)`): "<scale name>\n<the scale as .scl text>" (every degree in cents with nine decimals, at most about 14 KB for 1024 degrees). The window writes it when a scale is chosen (`chooseScale` -> `sendScaleData`, empty for 12-TET), and ONCE for a project made before this (`uiIdle`, 90 frames after opening: a scale that is in the library but has no data is stored). The plug-in's loader thread uses the data when its name is the chosen name (so a half-updated pair never plays the wrong scale) and only otherwise reads the library file; the window does the same (`projectScaleBody`) and shows "(kept in the project)" when the library does not have the name. `src/scl.h` got `scl_parse_lines` (the old loop as a template), `scl_parse_text` and `scl_serialize`; `scl_load` is built on them (the old Xlib build still compiles). Offline test (scratchpad, not kept): text parse, round trip (max error 4e-10 cents), 1024 degrees = 14423 bytes, refusals. Not tested: the sound of a project scale on a machine WITHOUT the file (the loader path), in a host. Docs: README and `docs/ScalaTuner.md` (two sentences); `docs/ScalaTuner.odt` is hand-edited and NOT rebuilt (he adds the sentence by hand, as in 18 Nov). The old `src/` plug-in still stores the name only.
