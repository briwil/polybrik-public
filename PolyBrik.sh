#!/bin/sh
# PolyBrik launcher for Knulli. PolyBrik talks to the sound card directly, so Knulli's
# sound system is stopped while it runs and started again with Knulli's own scripts.
cd "$(dirname "$0")" || exit 1
echo "started $(date)" > polybrik.log
exec >> polybrik.log 2>&1
set -x

MIXER=/tmp/polybrik.mixer
alsactl -f "$MIXER" store 0               # speaker and level settings as Knulli has them now

/etc/init.d/S06audio stop
killall wireplumber pipewire-pulse
sleep 1
alsactl -f "$MIXER" restore 0             # stopping the sound system can switch the speaker off
amixer -q -c 0 sset LINEOUT on

export DEVICE=knulli
export AUDIODEV=hw:0,0
mkdir -p PolyBrik
chmod +x PolyBrik.pak/tracker-sdl
./PolyBrik.pak/tracker-sdl --sd "$PWD/PolyBrik" --fullscreen
echo "exit code: $?"

/etc/init.d/S06audio restart              # starts one copy of each; "start" would reset the mixer
/etc/init.d/S27audioconfig start          # your output device and volume
alsactl -f "$MIXER" restore 0
# A stray number on its own line stops every game and port from launching.
sed -i '/^[0-9][0-9]*[[:space:]]*$/d' /userdata/system/knulli.conf
sync
