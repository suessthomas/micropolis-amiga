#!/bin/bash
# Runs AmigaDOS commands in FS-UAE on Linux (also WSL with WSLg) and waits until they are done: for the measurements in
# docs/. Boots a COPY of an installed AmigaOS 3.2 system disk (the original is never written), with the game drawer of the
# last build as the drive MTest:, and runs the commands from MTest:cmd.script. Results: write them to MTest:r/...,
# which is out/fsuae/mt/r/ here.
#
# usage: tools/bench/fsuae_run.sh MACHINE "commands" [seconds]
#   MACHINE  a3000   68030 25 MHz cycle-exact, ECS, Picasso IV (RTG)
#            a4000   68030 25 MHz cycle-exact, AGA, no graphics card
#            a1200   68020 14 MHz cycle-exact, AGA, 8 MB fast RAM
#            a3000-060  68060, not cycle-exact (FS-UAE has no exact 040/060 timing), Picasso IV
#   commands several lines are fine; the current directory is the game drawer, e.g.
#            'micropolis cities/haight.cty debug size=640x480 quit=20
#             copy micropolis.log MTest:r/haight.log'
#
# Settings (environment): OS_HDF the system disk (default ~/FS-UAE/Hard Drives/OS32_030.hdf), KICKDIR the Kickstart ROMs
# (A3000.47.115.rom, A4000.47.115.rom, A1200.47.115.rom; picasso_iv_flash.rom for the RTG machines), CHIP the chip RAM
# in KB (default 2048), GAME the game drawer
# (default: the build's share directory). Needs fs-uae and Docker (xdftool from the cross compiler image).
#
# Why cycle-exact: FS-UAE honours a CPU frequency only in cycle-exact mode, and cycle-exact is silently off when the
# 68030 MMU is emulated; so the 68030 machines have no MMU. Timings of the 68060 machine are rough.
set -euo pipefail
cd "$(dirname "$0")/../.."
MACHINE="${1:?machine: a3000 a4000 a1200 a3000-060}"; CMDS="${2:?commands}"; SECS="${3:-600}"
OS_HDF="${OS_HDF:-$HOME/FS-UAE/Hard Drives/OS32_030.hdf}"
KICKDIR="${KICKDIR:-$HOME/FS-UAE/Kickstarts}"
GAME="${GAME:-$HOME/dev/AmigaProjekt/workbench/share/Micropolis}"
F=$PWD/out/fsuae
mkdir -p "$F/base/Kickstarts" "$F/mt/r"
if [ ! -f "$F/os.hdf" ]; then                                   # once: a copy of the system disk that runs our script at boot
    cp "$OS_HDF" "$F/os.hdf"
    printf 'If EXISTS MTest:cmd.script\n  CD MTest:Micropolis\n  Execute MTest:cmd.script\n  echo DONE >MTest:done.txt\nEndIf\n' > "$F/hook.txt"
    docker run --rm -v "$F":/f -u "$(id -u):$(id -g)" sacredbanana/amiga-compiler:m68k-amigaos sh -c \
        'xdftool /f/os.hdf read s/user-startup /f/us.txt && cat /f/hook.txt >> /f/us.txt && xdftool /f/os.hdf delete s/user-startup && xdftool /f/os.hdf write /f/us.txt s/user-startup' >/dev/null
fi
[ -f "$KICKDIR/picasso_iv_flash.rom" ] && cp "$KICKDIR/picasso_iv_flash.rom" "$F/base/Kickstarts/"
rm -rf "$F/mt/Micropolis"; cp -R "$GAME" "$F/mt/Micropolis"
printf 'FailAt 21\n%s\n' "$CMDS" > "$F/mt/cmd.script"      # a failing command must not stop the run
rm -f "$F/mt/done.txt"

case "$MACHINE" in
    a3000)     MODEL=A3000; ROM=A3000; CPU="cpu = 68030
uae_cpu_speed = real
uae_cpu_cycle_exact = true
uae_cpu_frequency = 25000000
uae_mmu_model = 0"; GFX="graphics_card = picasso-iv-z3
graphics_card_memory = 4096";;
    a3000-060) MODEL=A3000; ROM=A3000; CPU="cpu = 68060
uae_cpu_speed = max
uae_cpu_throttle = -250"; GFX="graphics_card = picasso-iv-z3
graphics_card_memory = 4096";;
    a4000)     MODEL=A4000; ROM=A4000; CPU="cpu = 68030
uae_cpu_speed = real
uae_cpu_cycle_exact = true
uae_cpu_frequency = 25000000
uae_mmu_model = 0"; GFX="";;
    a1200)     MODEL=A1200; ROM=A1200; CPU="cpu = 68020
uae_cpu_speed = real
uae_cpu_cycle_exact = true
uae_cpu_frequency = 14187580"; GFX="";;
    *) echo "unknown machine $MACHINE" >&2; exit 1;;
esac
cat > "$F/run.fs-uae" <<EOF
[fs-uae]
amiga_model = $MODEL
kickstart_file = $KICKDIR/$ROM.47.115.rom
$CPU
jit_compiler = 0
uae_cpu_multiplier = 0
chip_memory = ${CHIP:-2048}
fast_memory = 8192
$GFX
hard_drive_0 = $F/os.hdf
hard_drive_1 = $F/mt
hard_drive_1_label = MTest
fullscreen = 0
EOF
fs-uae --base_dir="$F/base" "$F/run.fs-uae" > "$F/fs-uae.log" 2>&1 & P=$!
for i in $(seq 1 "$SECS"); do [ -f "$F/mt/done.txt" ] && break; kill -0 $P 2>/dev/null || break; sleep 1; done
kill $P 2>/dev/null; sleep 2; kill -9 $P 2>/dev/null || true
[ -f "$F/mt/done.txt" ] && echo "done after $i s, results in out/fsuae/mt/r/" || { echo "not done after $i s (see out/fsuae/fs-uae.log)"; exit 1; }
