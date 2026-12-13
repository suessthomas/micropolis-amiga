#!/bin/bash
# Runs AmigaDOS commands in WinUAE for Linux (the Unix port of WinUAE) and waits until they are done; the counterpart of
# fsuae_run.sh, with WinUAE's more exact chipset timing. Boots the same COPY of the AmigaOS 3.2 system disk as
# fsuae_run.sh (out/fsuae/os.hdf, made by fsuae_run.sh on its first run; the original is never written), with the game
# drawer of the last build as the drive MTest:, and runs the commands from MTest:cmd.script. Results: write them to
# MTest:r/..., which is out/fsuae/mt/r/ here. Never run it at the same time as fsuae_run.sh (they share out/fsuae).
#
# usage: tools/bench/winuae_run.sh MACHINE "commands" [seconds]
#   MACHINE  a3000      68030 25 MHz cycle-exact, ECS, Picasso IV (RTG)
#            a4000      68030 25 MHz cycle-exact, AGA, no graphics card
#            a1200      68020 14 MHz cycle-exact, AGA, 8 MB fast RAM
#            a3000-060  68060 50 MHz "cycle-exact" (WinUAE: exact memory/chipset accesses, the CPU's own timing is
#                       approximate), Picasso IV
#   commands as in fsuae_run.sh
#
# Settings (environment): KICKDIR the Kickstart ROMs (as fsuae_run.sh; picasso_iv_flash.rom for the RTG machines),
# CHIP the chip RAM in KB (default 2048), GAME the game drawer, SHOW=1 keeps the window on top (default: it opens anyway;
# WinUAE has no hidden mode).
set -euo pipefail
cd "$(dirname "$0")/../.."
MACHINE="${1:?machine: a3000 a4000 a1200 a3000-060}"; CMDS="${2:?commands}"; SECS="${3:-600}"
KICKDIR="${KICKDIR:-$HOME/FS-UAE/Kickstarts}"
GAME="${GAME:-$HOME/dev/AmigaProjekt/workbench/share/Micropolis}"
F=$PWD/out/fsuae; W=$PWD/out/winuae
mkdir -p "$W" "$F/mt/r"
[ -f "$F/os.hdf" ] || { echo "out/fsuae/os.hdf is missing: run tools/bench/fsuae_run.sh once first" >&2; exit 1; }
pgrep -x fs-uae >/dev/null && { echo "FS-UAE is running: it shares out/fsuae" >&2; exit 1; }
pgrep -x winuae >/dev/null && { echo "WinUAE is running already" >&2; exit 1; }
PIVDIR=$HOME/Documents/WinUAE/Kickstarts                          # WinUAE looks for the Picasso IV flash ROM only there
[ -f "$KICKDIR/picasso_iv_flash.rom" ] && [ ! -f "$PIVDIR/picasso_iv_flash.rom" ] && { mkdir -p "$PIVDIR"; cp "$KICKDIR/picasso_iv_flash.rom" "$PIVDIR/"; }
rm -rf "$F/mt/Micropolis"; cp -R "$GAME" "$F/mt/Micropolis"
printf 'FailAt 21\n%s\n' "$CMDS" > "$F/mt/cmd.script"      # a failing command must not stop the run
rm -f "$F/mt/done.txt"

CHIPSET=ecs; CHIPCOMP=A3000; GFX=""; FAST="z3mem_size=8"
PIV="gfxcard_type=PicassoIV_Z3
gfxcard_size=4"
case "$MACHINE" in
    a3000)     ROM=A3000; CPU="cpu_type=68030
cpu_model=68030
cpu_speed=real
cpu_cycle_exact=true
cpu_memory_cycle_exact=true
cpu_frequency=25000000"; GFX="$PIV";;
    a3000-060) ROM=A3000; CPU="cpu_type=68060
cpu_model=68060
fpu_model=68060
cpu_speed=real
cpu_cycle_exact=true
cpu_memory_cycle_exact=true
cpu_frequency=50000000"; GFX="$PIV";;
    a4000)     ROM=A4000; CHIPSET=aga; CHIPCOMP=A4000; CPU="cpu_type=68030
cpu_model=68030
cpu_speed=real
cpu_cycle_exact=true
cpu_memory_cycle_exact=true
cpu_frequency=25000000";;
    a1200)     ROM=A1200; CHIPSET=aga; CHIPCOMP=A1200; FAST="fastmem_size=8"; CPU="cpu_type=68020
cpu_model=68020
cpu_speed=real
cpu_cycle_exact=true
cpu_memory_cycle_exact=true
cpu_frequency=14187580
cpu_24bit_addressing=true";;
    *) echo "unknown machine $MACHINE" >&2; exit 1;;
esac
cat > "$W/run.uae" <<EOF
config_description=Micropolis test $MACHINE
use_gui=no
kickstart_rom_file=$KICKDIR/$ROM.47.115.rom
$CPU
cpu_compatible=true
cachesize=0
chipset=$CHIPSET
chipset_compatible=$CHIPCOMP
collision_level=playfields
blitter_cycle_exact=true
chipmem_size=$(( ${CHIP:-2048} / 512 ))
fastmem_size=0
$FAST
$GFX
hardfile2=rw,DH0:$F/os.hdf,0,0,0,512,0,,uae
filesystem2=rw,MTest:MTest:$F/mt,-128
sound_output=none
EOF
case "$MACHINE" in a3000|a3000-060|a4000) echo "cpu_24bit_addressing=false" >> "$W/run.uae";; esac
winuae -f "$W/run.uae" > "$W/winuae.log" 2>&1 & P=$!
T0=$SECONDS
for i in $(seq 1 "$SECS"); do [ -f "$F/mt/done.txt" ] && break; kill -0 $P 2>/dev/null || break; sleep 1; done
sleep 1
kill $P 2>/dev/null || true; wait $P 2>/dev/null || true
if [ -f "$F/mt/done.txt" ]; then echo "done after $((SECONDS - T0)) s, results in out/fsuae/mt/r/"; else echo "not done after $SECS s (see out/winuae/winuae.log)"; fi
