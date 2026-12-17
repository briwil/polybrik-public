# Console Drums (.psyn)

Drum synth plugin for PolyBrik / Tracker CE. So far: the kick only.

The sound engine (`lxr/`, GPL-3.0, see `lxr/LICENSE` and `lxr/NOTICE.md`), `shim/`,
`console_drums.c` and `mod_targets.c` are copied from
[briwil/console-mpc](https://github.com/briwil/console-mpc), `console/pi-app/drums/`.
This is a modified version, not official Erica Synths firmware.

Build: `./build.sh`, then copy `build/CDRUM.psyn` to the SD data folder's `System/Synths/`.
