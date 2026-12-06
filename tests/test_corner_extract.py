"""Tier 2 corner test: extract corner.zip and verify size / CRC / mtime.

Full extraction into a tempdir, then for each extracted file:
    - size matches the oracle
    - CRC32 of the actual bytes matches the oracle
    - mtime matches the oracle (platform-conditional)

Platform-conditional mtime check:
    - macOS / Linux / Windows / BSD / DOS-via-emu2: full 2-second mtime check.
    - CCP/M-86 (`CPM86_HOST=1` env flag): mtime check skipped. The current
      unzip port's `close_outfile()` does not restore SFCB timestamps — a
      separate porting task. See tests/corner/PLAN.md section "Timestamps".

Fixture `unzip_binary`: /usr/bin/unzip by default; UNZIP env to override.
"""

import json
import os
import shutil
import subprocess
import time
import zlib
from datetime import datetime, timezone
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CORNER_DIR = HERE / "corner"
CORNER_ZIP = CORNER_DIR / "corner.zip"
EXPECTED_JSON = CORNER_DIR / "expected_extract.json"

MTIME_SKIP_PLATFORMS = {"cpm86"}
HOST_PLATFORM = os.environ.get("CORNER_HOST_PLATFORM", "").lower()


@pytest.fixture(scope="module")
def unzip_binary():
    env = os.environ.get("UNZIP")
    if env:
        return env
    found = shutil.which("unzip")
    if not found:
        pytest.skip("unzip binary not found (set UNZIP env var to override)")
    return found


@pytest.fixture(scope="module")
def extracted(tmp_path_factory, unzip_binary):
    assert CORNER_ZIP.is_file(), (
        f"{CORNER_ZIP} missing — run tests/corner/regenerate.sh"
    )
    out = tmp_path_factory.mktemp("corner-extract")
    subprocess.run(
        [unzip_binary, "-o", str(CORNER_ZIP), "-d", str(out)],
        check=True,
        capture_output=True,
    )
    return out


@pytest.fixture(scope="module")
def oracle():
    assert EXPECTED_JSON.is_file(), (
        f"{EXPECTED_JSON} missing — run tests/corner/regenerate.sh"
    )
    return json.loads(EXPECTED_JSON.read_text())


def test_extract_all_files_present(extracted, oracle):
    missing = [name for name in oracle if not (extracted / name).is_file()]
    assert not missing, f"missing extracted files: {missing}"


def test_extract_sizes(extracted, oracle):
    mismatches = []
    for name, info in oracle.items():
        actual = (extracted / name).stat().st_size
        if actual != info["size"]:
            mismatches.append(
                f"{name}: expected size {info['size']}, got {actual}"
            )
    assert not mismatches, "\n".join(mismatches)


def test_extract_crcs(extracted, oracle):
    mismatches = []
    for name, info in oracle.items():
        data = (extracted / name).read_bytes()
        actual = f"{zlib.crc32(data):08x}"
        if actual != info["crc32"]:
            mismatches.append(
                f"{name}: expected CRC32 {info['crc32']}, got {actual}"
            )
    assert not mismatches, "\n".join(mismatches)


@pytest.mark.skipif(
    HOST_PLATFORM in MTIME_SKIP_PLATFORMS,
    reason=f"mtime preservation not implemented on {HOST_PLATFORM} port",
)
def test_extract_mtimes(extracted, oracle):
    mismatches = []
    for name, info in oracle.items():
        actual_mtime = (extracted / name).stat().st_mtime
        # Expected timestamp is stored as naive ISO (local time, as ZIP
        # itself stores). Parse in whatever the host's local TZ is; the
        # regenerate script sets TZ=UTC during touch, so if this test
        # runs in a different TZ the comparison is still consistent as
        # long as the extracting unzip respects the ZIP's stored local
        # time the same way regenerate did. Use 2-sec tolerance (ZIP's
        # native resolution).
        expected_naive = datetime.fromisoformat(info["mtime_iso"])
        actual_dt = datetime.fromtimestamp(actual_mtime)
        delta = abs((actual_dt - expected_naive).total_seconds())
        if delta > 2:
            mismatches.append(
                f"{name}: expected mtime {expected_naive}, "
                f"got {actual_dt} (delta {delta}s)"
            )
    assert not mismatches, "\n".join(mismatches)
