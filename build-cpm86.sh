#!/bin/sh
# build-cpm86.sh -- build CP/M-86 unzip using Open Watcom V2 CP/M-86 toolchain.
#
# Output: cpm86/UNZIP.CMD (and UNZIPSFX.CMD)
#
# Requires the OW2 cpm86-aux-lib branch with clibl.lib installed under
# $OW/lib286/cpm86/ (run build-lib.sh MODEL=l in the watcom-cpm86-libc tree).
#
# Usage:
#   bash build-cpm86.sh               # build with default OW path
#   OW=/path/to/ow bash build-cpm86.sh

set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)

# Locate Open Watcom.  Prefer the in-tree OW2 fork used by the CP/M-86 clib.
if [ -z "${OW:-}" ]; then
    candidate="$root/../open-watcom-v2"
    if [ -d "$candidate" ]; then
        OW=$(CDPATH= cd -- "$candidate" && pwd -P)
    fi
fi
: "${OW:?ERROR: set OW to the Open Watcom root (directory containing bld/ and rel/)}"

B="$OW/bld"
WCC="$B/cc/i86/osxa64/binbuild/wcc.exe"
WLINK="$B/wl/osxa64/wlink.exe"

# CP/M-86 clib install dir (produced by watcom-cpm86-libc/build-lib.sh MODEL=l)
LIBDIR="${LIBDIR:-$OW/lib286/cpm86}"

for f in "$WCC" "$WLINK"; do
    [ -x "$f" ] || { printf 'ERROR: %s not found\n' "$f" >&2; exit 1; }
done
[ -f "$LIBDIR/clibl.lib" ] || {
    printf 'ERROR: %s/clibl.lib not found.\n' "$LIBDIR" >&2
    printf '       Run: cd %s/contrib/ravn/watcom-cpm86-libc && MODEL=l bash build-lib.sh\n' "$OW" >&2
    exit 1
}

build="$root/build-cpm86"
out="$root/cpm86"
mkdir -p "$build" "$out"
rm -f "$out"/*.CMD "$out"/*.cmd

log="$build/build.log"
: > "$log"

# Compilation flags:
#   -bt=dos       CP/M-86 uses the DOS 16-bit code path in the OW clib
#   -ml           large memory model (far code + far data) for deflate window
#   -0            8086 baseline
#   -DCPM86       enable our platform port
#   -DNO_ASM      no hand-assembled CRC (pure C)
#   -DSMALL_MEM   tighter buffer sizes (MED_MEM set via cpm86cfg.h does this)
#   -DWSIZE=8192  32 KB window exceeds near-heap; use 8 KB sliding window
#   -DNO_AES      skip AES encryption (reduces size; CCP/M-86 has no entropy)
#   -DNO_CRYPT    skip classic Zip 2.0 encryption (further size reduction)
#   -d0           no debug info
#   -zq           quiet
#   -ot           optimize for time
common="-bt=dos -ml -0 -d0 -zq -ot -DCPM86 -DNO_ASM -DNO_AES -DNO_CRYPT"
# Include paths: OW clib headers first, then unzip60 sources
inc="-I$B/lib_misc/h -I$B/clib/h -I$B/watcom/h -I$B/hdr/dos/h"

uz="$root/unzip60"
objs=""

compile_u() {
    name=$1; shift
    obj="$build/unzip_${name}.obj"
    printf 'CC  unzip  %s\n' "$name.c"
    if ! (cd "$uz" && "$WCC" $common $inc "$@" -fo="$obj" "$name.c") >> "$log" 2>&1; then
        printf 'ERROR: %s compilation failed. See %s\n' "$name.c" "$log" >&2
        tail -30 "$log" >&2; exit 1
    fi
    objs="$objs $obj"
}

compile_plat() {
    obj="$build/unzip_cpm86.obj"
    printf 'CC  unzip  cpm86/cpm86.c\n'
    # Add cpm86/h so cpm86.c can include tinycpm.h (getch via BDOS fn 6)
    if ! (cd "$uz" && "$WCC" $common $inc "-I$B/clib/cpm86/h" -fo="$obj" cpm86/cpm86.c) >> "$log" 2>&1; then
        printf 'ERROR: cpm86/cpm86.c compilation failed. See %s\n' "$log" >&2
        tail -30 "$log" >&2; exit 1
    fi
    objs="$objs $obj"
}

compile_uz_extra() {
    name=$1; src=$2
    obj="$build/unzip_${name}.obj"
    printf 'CC  unzip  %s\n' "$src"
    if ! (cd "$uz" && "$WCC" $common $inc -fo="$obj" "$src") >> "$log" 2>&1; then
        printf 'ERROR: %s compilation failed. See %s\n' "$src" "$log" >&2
        tail -30 "$log" >&2; exit 1
    fi
    objs="$objs $obj"
}

compile_clib() {
    src=$1; name=$2
    obj="$build/clib_${name}.obj"
    printf 'CC  clib    %s\n' "$src"
    if ! "$WCC" -bt=dos -ml -0 -d0 -zq -DCPM86 \
        -I"$B/lib_misc/h" -I"$B/clib/h" -I"$B/clib/streamio/h" \
        -I"$B/clib/string/h" -I"$B/watcom/h" -I"$B/hdr/dos/h" \
        -fo="$obj" "$B/clib/$src" >> "$log" 2>&1; then
        printf 'ERROR: clib/%s compilation failed. See %s\n' "$src" "$log" >&2
        tail -30 "$log" >&2; exit 1
    fi
    objs="$objs $obj"
}

# Core unzip sources (same set as DOS16 build)
for m in unzip crc32 crypt envargs explode extract fileio globals \
         inflate list match process ttyio unreduce unshrink zipinfo; do
    compile_u "$m"
done
compile_plat

# wzaes.c is guarded by #ifndef NO_AES so we can't use it.
# ef_scan_for_wzaes + wzaes_overhead are stubbed in cpm86.c instead.

# Extra clib symbols not in clibl.lib (build-lib.sh curates a subset)
compile_clib "string/c/strnicmp.c"   strnicmp
compile_clib "string/c/snprintf.c"   snprintf

# Link -- pass file/library args directly (wlink under Wine mis-parses
# absolute Unix paths starting with '/' in @response files).
printf 'LINK unzip\n'
link_args="format cpm86 option dosseg option quiet option stack=8192"
link_args="$link_args name $out/UNZIP.CMD"
link_args="$link_args file $LIBDIR/cstartlm.obj"
for obj in $objs; do
    link_args="$link_args file $obj"
done
link_args="$link_args libpath $LIBDIR library clibl.lib"

# shellcheck disable=SC2086
if ! "$WLINK" $link_args >> "$log" 2>&1; then
    printf 'ERROR: unzip link failed. See %s\n' "$log" >&2
    tail -40 "$log" >&2; exit 1
fi

[ -s "$out/UNZIP.CMD" ] || { printf 'ERROR: UNZIP.CMD not produced\n' >&2; exit 1; }

printf '\nCP/M-86 build complete:\n'
ls -lh "$out/UNZIP.CMD"
printf '\nUsage on CP/M-86:\n'
printf '  UNZIP [-j] ARCHIVE.ZIP        (extract, -j junks paths)\n'
printf '  UNZIP -t  ARCHIVE.ZIP         (test)\n'
printf '  UNZIP -l  ARCHIVE.ZIP         (list)\n'
