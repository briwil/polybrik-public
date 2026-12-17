# Console Drums (.psyn)

Drum synth plugin for PolyBrik / Tracker CE. So far: kick, snare and hi-hat. In any octave, D plays the snare, F# the closed hat, A# the open hat, and every other note the kick.

The sound engine (`lxr/`, GPL-3.0, see `lxr/LICENSE` and `lxr/NOTICE.md`), `shim/`,
`console_drums.c` and `mod_targets.c` are copied from
[briwil/console-mpc](https://github.com/briwil/console-mpc), `console/pi-app/drums/`.
This is a modified version, not official Erica Synths firmware.

Changes to the engine for the plugin: the volume ramp in `BufferTools.h` is single precision, and
`fmaf` is built in (the library call left the kick silent).

Build: `./build.sh`, then copy `build/CDRUM.psyn` to the SD data folder's `System/Synths/`.
