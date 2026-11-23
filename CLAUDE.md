# ScalaTuner — working notes

See `README.md` for what the plugin is. This file is the dated history of changes, same convention as the other repos in this family (ReaAC, ReaCat, ReaMaskM, ...).

## Grid stripe hover: cents from root — 18 November 2026, committed and pushed (362abfb)

tjingboem asked how to see more information about where a division stripe sits, relatively speaking. First tried replacing the stripe's plain degree-number label with its cents value, but tjingboem stopped that and clarified: keep the degree number exactly as it was, and show the extra information on HOVER instead.

Built in `src/gui.cc`:
- `struct Gui` gained `mouse_x, mouse_y` (zero-initialized by `new Gui()`'s value-init, no explicit init needed), updated on every `MotionNotify` in `on_motion()` (previously it only used the event's `x`/`y` transiently for slider/scroll dragging, never stored the pointer position).
- The grid-strip draw loop in `draw()` now also hit-tests the stored mouse position against each stripe's `x` (±5px) and the stripe's vertical extent (`gy` to `gy+70`); when hovering, a small readout is drawn at the top-right of the grid panel: "deg N · C.C c" (cents from root, `scl.oct[i-1]*1200.0`) for any stripe, or "1/1 (root)" for the first one. No background box, just text — consistent with the rest of the GUI's plain readouts (the pitch-error meters etc.).
- The GUI redraws continuously via the existing 33ms CLAP timer (`gui_on_timer`), so the hover readout updates live with no extra redraw plumbing needed.

`docs/ScalaTuner.md` updated with one sentence under "The grid strip"; `docs/ScalaTuner.odt` was NOT rebuilt from it — that file was hand-edited to add real screenshots and spectrograms (commit `2396a97`, "edited by hand"), and `tools/make_manual.py`'s automated pipeline has no way to re-embed those images, so rebuilding it from the `.md` would have silently discarded them. Caught before committing (a first rebuild attempt shrank the `.odt` from ~998KB to ~16KB); reverted. The illustrated manual still needs a human hand to add this one sentence, same as its images were added.
