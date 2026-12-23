DPF patch for ScalaTuner ([PROJECT-SCALES], 23 Dec 2026). CMakeLists.txt copies DPF into the build folder and, in
distrho/src/DistrhoPluginCLAP.cpp, replaces the text of anchorN.txt (which must occur exactly once) by replaceN.txt.
The result: d_stateFilter, the same hook as in ReaSamp's patched DPF. Written for DPF 4238e1c.
