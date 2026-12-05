#!/bin/bash
# Is a change of the simulation core bit-identical? Builds the core natively twice, from a git revision (default: the
# last tag) and from the working tree, runs every city with several seeds for N steps in both and compares the state hashes
# after every step (tools/native/statehash.h: map, power, population, traffic, pollution, crime, land value, funds ...).
#
# usage: tools/bench/core_compare.sh [REV] [STEPS] [SEEDS] [EXTRA CFLAGS for the new build]
#   REV    git revision to compare with (default: the newest tag)
#   STEPS  CityTime steps per run (default 480 = 10 game years; 48 = one year)
#   SEEDS  seeds per city (default "777 1 4242 31337 99 2026")
#   e.g.   tools/bench/core_compare.sh v0.8.20 480
#          tools/bench/core_compare.sh HEAD 96 "777" -DNO_FAST_SCAN    (the original code paths against the fast ones)
#
# Needs a C compiler for the build machine (cc). Without one, the script runs itself in the Docker image of the cross
# compiler, which also has an x86-64 Linux gcc (its plain "ld" is the Amiga linker, so -B points gcc to the GNU one).
set -euo pipefail
cd "$(dirname "$0")/../.."
REV="${1:-$(git describe --tags --abbrev=0)}"; STEPS="${2:-480}"; SEEDS="${3:-777 1 4242 31337 99 2026}"; EXTRA="${4:-}"

if [ -z "${IN_DOCKER:-}" ] && ! command -v cc >/dev/null 2>&1; then
    exec docker run --rm -v "$PWD":/p -w /p -e IN_DOCKER=1 -u "$(id -u):$(id -g)" sacredbanana/amiga-compiler:m68k-amigaos \
         bash tools/bench/core_compare.sh "$REV" "$STEPS" "$SEEDS" "$EXTRA"
fi
CC=cc; BFLAG=""
if [ -n "${IN_DOCKER:-}" ]; then
    CC=x86_64-linux-gnu-gcc-16; mkdir -p /tmp/ld; ln -sf "$(command -v x86_64-linux-gnu-ld.bfd)" /tmp/ld/ld; BFLAG="-B/tmp/ld"
fi
CFLAGS="-DOSF1 -DIS_INTEL -std=gnu89 -w -fno-strict-aliasing -O1 -fsingle-precision-constant -ffp-contract=off -fpermissive"

OUT=out/compare; rm -rf "$OUT"; mkdir -p "$OUT/old" "$OUT/new"
git archive "$REV" src/core src/amiga tools/native | tar -x -C "$OUT/old"
mkdir -p "$OUT/new/src" "$OUT/new/tools"; cp -R src/core src/amiga "$OUT/new/src/"; cp -R tools/native "$OUT/new/tools/"

build() {   # dir, extra flags
    local d="$1"; shift
    for f in "$d"/src/core/*.c "$d"/src/amiga/ui_core.c "$d"/tools/native/headless_native.c; do
        $CC $CFLAGS "$@" -I"$d/src/core" -I"$d/src/amiga" -c "$f" -o "$d/$(basename "$f" .c).o" 2>/dev/null
    done
    $CC $BFLAG -Wl,--wrap=gettimeofday -o "$d/headless_native" "$d"/*.o -lm
}
build "$OUT/old"
build "$OUT/new" $EXTRA
mkdir -p "$OUT/run"; ln -sfn "$PWD/upstream/res" "$OUT/run/res"

ROOT="$PWD"; same=0; diff=0
for city in upstream/cities/*.cty release/cities/*.cty; do
    for seed in $SEEDS; do
        a=$( cd "$OUT/run" && ../old/headless_native "$ROOT/$city" "$STEPS" hash "$seed" | grep '^S' ) || true
        b=$( cd "$OUT/run" && ../new/headless_native "$ROOT/$city" "$STEPS" hash "$seed" | grep '^S' ) || true
        if [ -n "$a" ] && [ "$a" = "$b" ]; then same=$((same + 1))
        else
            diff=$((diff + 1))
            # the first step that differs, and which tables differ there
            first=$(paste -d'|' <(echo "$a") <(echo "$b") | awk -F'|' '$1 != $2 {
                n = split($1, x, " "); split($2, y, " "); t = "";
                for (i = 2; i <= n; i++) if (x[i] != y[i]) { split(x[i], k, "="); t = t " " k[1] }
                print x[1] ":" t; exit }')
            [ -z "$b" ] && first="the new build gave no output"
            [ -z "$a" ] && first="the old build gave no output"
            echo "DIFFERENT: $(basename "$city") seed $seed, first at step ${first:-?}"
        fi
    done
done
echo "$REV against the working tree, $STEPS steps: $same runs identical, $diff different"
[ "$diff" -eq 0 ]
