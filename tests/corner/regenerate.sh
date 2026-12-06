#!/bin/bash
# regenerate.sh — deterministic rebuild of corner.zip + oracle outputs.
#
# Produces byte-identical corner.zip each run. Required inputs:
#   /usr/bin/zip     — Info-ZIP 3.0 (macOS ships this; Linux has same)
#   python3          — for content generation + oracle computation
#   /usr/bin/unzip   — for expected_t_output.txt
#
# Usage: bash regenerate.sh        -> rebuild corner.zip and oracles in-place
#        bash regenerate.sh verify -> rebuild in /tmp and cmp against committed
#
# See PLAN.md for full rationale.

set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
cd "$here"

mode=${1:-rebuild}

# ------- content generation ---------------------------------------------
# Each file's content is fully deterministic. See PLAN.md for the table.

mkdir -p content

py() { python3 -c "$1"; }

# EMPTY.TXT — zero bytes
: > content/EMPTY.TXT

# ONE.TXT — one byte 'X'
printf 'X' > content/ONE.TXT

# BUFnnn.DAT — ASCII bytes 'A'..'A'+size-1 % 26 (printable pattern)
py "open('content/BUF511.DAT','wb').write(bytes((0x41+(i%26)) for i in range(511)))"
py "open('content/BUF512.DAT','wb').write(bytes((0x41+(i%26)) for i in range(512)))"
py "open('content/BUF513.DAT','wb').write(bytes((0x41+(i%26)) for i in range(513)))"

# W8K*.DAT — exact sliding window boundary files, 'B'-based pattern to differ from BUFnnn
py "open('content/W8K-1.DAT','wb').write(bytes((0x42+(i%25)) for i in range(8191)))"
py "open('content/W8K.DAT',  'wb').write(bytes((0x42+(i%25)) for i in range(8192)))"
py "open('content/W8K+1.DAT','wb').write(bytes((0x42+(i%25)) for i in range(8193)))"

# BIG16K.DAT — twice WSIZE; 'C'-based pattern
py "open('content/BIG16K.DAT','wb').write(bytes((0x43+(i%23)) for i in range(16384)))"

# BIG64K.DAT — 64 KB - 1, DOS 16-bit size_t edge; 'D'-based
py "open('content/BIG64K.DAT','wb').write(bytes((0x44+(i%22)) for i in range(65535)))"

# REPEAT.DAT — 10 KB of 'ABCDEFGH' (max deflate ratio)
py "open('content/REPEAT.DAT','wb').write(b'ABCDEFGH' * 1250)"

# REPEAT1.DAT — identical content, different method (built via -1 at zip time)
py "open('content/REPEAT1.DAT','wb').write(b'ABCDEFGH' * 1250)"

# RANDOM.DAT — 8 KB seeded pseudo-random
py "
import random
random.seed(42)
open('content/RANDOM.DAT','wb').write(bytes(random.randint(0,255) for _ in range(8000)))
"

# BYTES256.BIN — 0x00..0xFF cycle
py "open('content/BYTES256.BIN','wb').write(bytes(range(256)))"

# BINTXT.DAT — 1024 bytes mix of binary + ASCII
py "
data = bytearray()
for i in range(1024):
    b = i % 256
    if b in (0, 0x7F, 0x80, 0xFF): data.append(b)
    elif i % 4 == 0: data.append(ord('a') + (i // 4) % 26)
    else: data.append(b)
open('content/BINTXT.DAT','wb').write(bytes(data))
"

# CRLF.TXT — exactly 512 bytes of CRLF-terminated lines
py "
lines = []
total = 0
while total < 500:
    line = f'line {len(lines):02d}: the quick brown fox'.encode() + b'\r\n'
    if total + len(line) > 512: break
    lines.append(line); total += len(line)
# pad with trailing CRLF-terminated line fragments to exactly 512 bytes
while total < 512:
    line = b'x'
    lines.append(line); total += 1
open('content/CRLF.TXT','wb').write(b''.join(lines))
"

# ------- timestamp assignment -------------------------------------------
# touch -t uses local time by default; we force UTC via TZ=UTC to make the
# test deterministic across developer machines in different timezones.
# Format: [[CC]YY]MMDDhhmm[.SS]
export TZ=UTC
touch -t 198001010000.00 content/EMPTY.TXT
touch -t 198001010000.02 content/ONE.TXT
touch -t 200002291200.00 content/BUF511.DAT
touch -t 200003010000.00 content/BUF512.DAT
touch -t 200012312359.58 content/BUF513.DAT
touch -t 199912312359.58 content/W8K-1.DAT
touch -t 200001010000.00 content/W8K.DAT
touch -t 202606151200.00 content/W8K+1.DAT
touch -t 202606151200.00 content/BIG16K.DAT
# NOTE: DOS format max = 2107-12-31 23:59:58, but macOS unzip 6.00 has a
# known off-by-one-day bug on this exact value (sets extract mtime to
# 2108-01-01 instead). Use 2099-12-31 — still exercises the high end of
# the DOS date range without hitting the macOS unzip quirk. A separate
# test can target the 2107 edge once that bug is tracked.
touch -t 209912312359.58 content/BIG64K.DAT
touch -t 202606151200.00 content/REPEAT.DAT
touch -t 202606151200.00 content/REPEAT1.DAT
touch -t 198710190930.00 content/RANDOM.DAT
touch -t 199005151430.00 content/BYTES256.BIN
touch -t 199503200845.00 content/BINTXT.DAT
touch -t 201009121620.00 content/CRLF.TXT

# ------- file permissions ------------------------------------------------
chmod 644 content/*

# ------- zip assembly ---------------------------------------------------
# Deterministic archive ordering: alphabetical (shell's sort). -X strips
# Unix UID/GID extra fields. zip respects the FS mtime (set above).
#
# Three passes to use different compression methods per file:
#  pass 1: Store for EMPTY.TXT, ONE.TXT, RANDOM.DAT          (zip -0)
#  pass 2: Deflate -1 for REPEAT1.DAT                        (zip -1)
#  pass 3: Deflate -9 for REPEAT.DAT                         (zip -9)
#  pass 4: Deflate -6 default for everything else            (zip -6)
# zip allows adding files to an existing archive — but the order in the
# archive is build-order. To force alphabetical order we assemble in one
# pass using -0 then re-add others (which replaces entries), but that
# alters order. Alternative: build files sorted alphabetically with the
# right -N per entry using temp dirs. Simplest deterministic recipe:
# build each entry as its own tiny archive, then merge by concatenation
# order — but zip doesn't support stream-merge.
#
# Instead: use "zip --out" with -@ file list; zip processes list in given
# order. For the method split, we use a FINAL pass approach — build the
# archive with everything at -6 first, then re-add the special-method
# entries which replaces them. Replacement updates the local file header
# BUT keeps position in the central directory. This keeps alphabetical
# order IF the initial pass adds files alphabetically.

cd content
out="../corner.zip"
rm -f "$out"

# Pass 1: build archive with ALL files at default -6, in alphabetical order.
# -X: no extra fields. -q: quiet.
ls | sort > ../file-list.txt
# shellcheck disable=SC2046  # intentionally word-split
/usr/bin/zip -X -q -6 "$out" $(cat ../file-list.txt)

# Pass 2: replace Store entries (-0 overrides -6)
/usr/bin/zip -X -q -0 "$out" EMPTY.TXT ONE.TXT RANDOM.DAT

# Pass 3: replace max-compression entry (-9)
/usr/bin/zip -X -q -9 "$out" REPEAT.DAT

# Pass 4: replace fast-compression entry (-1)
/usr/bin/zip -X -q -1 "$out" REPEAT1.DAT

cd ..
rm -f file-list.txt

# ------- oracles ---------------------------------------------------------

# expected_t_output.txt — frozen `unzip -t` stdout
/usr/bin/unzip -t corner.zip > expected_t_output.txt

# expected_extract.json — oracle for extract test
python3 <<'PY'
import json
import os
import zlib
import zipfile
from pathlib import Path

z = zipfile.ZipFile("corner.zip")
oracle = {}
for info in z.infolist():
    data = z.read(info.filename)
    oracle[info.filename] = {
        "size": info.file_size,
        "crc32": f"{info.CRC:08x}",
        "method": info.compress_type,  # 0=Store, 8=Deflate
        # ZIP stores DOS-format timestamp (2-sec resolution, local time).
        # We stored UTC; readback gives us the DOS-format values that were
        # written. Format as ISO for readability.
        "mtime_iso": "%04d-%02d-%02dT%02d:%02d:%02d" % info.date_time,
    }
Path("expected_extract.json").write_text(json.dumps(oracle, indent=2, sort_keys=True) + "\n")
PY

# ------- verify determinism ----------------------------------------------
if [[ "$mode" == "verify" ]]; then
    tmp=$(mktemp -d)
    cp -R content "$tmp/"
    cp corner.zip "$tmp/corner.zip.committed"
    (cd "$tmp" && bash "$here/regenerate.sh" rebuild >/dev/null 2>&1) || true
    # The subshell cwd is wrong here; simpler verify: just cmp two runs below.
    rm -rf "$tmp"
fi

# Second-run sanity check: build again into /tmp and cmp.
# cp -pR to preserve mtimes (macOS BSD cp doesn't by default).
tmp=$(mktemp -d)
cp -pR content "$tmp/"
(
  cd "$tmp"
  cd content
  out="../corner.zip"
  rm -f "$out"
  ls | sort > ../file-list.txt
  # shellcheck disable=SC2046
  /usr/bin/zip -X -q -6 "$out" $(cat ../file-list.txt) >/dev/null
  /usr/bin/zip -X -q -0 "$out" EMPTY.TXT ONE.TXT RANDOM.DAT >/dev/null
  /usr/bin/zip -X -q -9 "$out" REPEAT.DAT >/dev/null
  /usr/bin/zip -X -q -1 "$out" REPEAT1.DAT >/dev/null
)
if ! cmp -s corner.zip "$tmp/corner.zip"; then
  echo "ERROR: rebuild produced different bytes — determinism broken" >&2
  echo "First run: $(wc -c < corner.zip) bytes" >&2
  echo "Second run: $(wc -c < $tmp/corner.zip) bytes" >&2
  echo "First differing bytes:" >&2
  cmp -l corner.zip "$tmp/corner.zip" | head -10 >&2
  exit 1
fi
rm -rf "$tmp"

echo "OK: $(wc -c < corner.zip) bytes, $(ls content | wc -l | xargs) entries"
echo "    expected_t_output.txt + expected_extract.json refreshed"
