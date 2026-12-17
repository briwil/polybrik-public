#!/bin/bash
# Builds build/CDRUM.psyn (needs arm-none-eabi-gcc with newlib).
set -e
cd "$(dirname "$0")"
SDK=../../tracker-ce/synth-plugin-sdk
S=lxr/Src/Soundengine
mkdir -p build
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mfp16-format=ieee \
    -mword-relocations -O3 -ffast-math -fsingle-precision-constant -ffunction-sections -fdata-sections \
    -fno-common -ffreestanding -fno-builtin -Dfmaf=__builtin_fmaf -w \
    -I shim -I lxr/Inc -I lxr/Inc/Soundengine -I lxr/Inc/Soundengine/DSPAudio -I $SDK/include \
    $(ls $S/DSPAudio/*.c $S/DSPAudio/FX/*.c $S/DSPAudio/FX/VerbTools/*.c) $S/FxBus.c \
    $S/MIDI/MidiParser.c $S/MIDI/ParameterArray.c $S/MIDI/MidiVoiceControl.c lxr/Src/Preset/initKit.c \
    mod_targets.c drum_plugin.c \
    -nostartfiles --specs=nano.specs --specs=nosys.specs -T psyn.ld \
    -Wl,--gc-sections -Wl,--emit-relocs -lm -o build/CDRUM.elf
python3 $SDK/tools/psyn_builder.py --elf build/CDRUM.elf --out build/CDRUM.psyn \
    --code-name CDRUM --display-name "Console Drums" --patch-folder CDRUM \
    --type-id-wave 60 --type-id-play-tracker 60 --default-voices 1 --max-voices 1 \
    --output-channels 1 --renders-aux 0 --has-sample-slots 0 --supports-idle-sleep 1
