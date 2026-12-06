"""Tier 1 corner test: `unzip -t corner.zip` CRC-verification.

Tests that every entry in the frozen corner.zip archive decompresses to
the correct bytes (as verified by the stored CRC32). No disk writes, no
filesystem assumptions, no timestamp semantics — just the decompression
engine itself.

See tests/corner/PLAN.md for the archive's design rationale.

Fixture `unzip_binary`: resolved to /usr/bin/unzip by default; override
via the UNZIP environment variable for emu2/CP/M-86/MAME runs.
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CORNER_DIR = HERE / "corner"
CORNER_ZIP = CORNER_DIR / "corner.zip"
EXPECTED_T = CORNER_DIR / "expected_t_output.txt"


@pytest.fixture(scope="module")
def unzip_binary():
    env = os.environ.get("UNZIP")
    if env:
        return env
    found = shutil.which("unzip")
    if not found:
        pytest.skip("unzip binary not found (set UNZIP env var to override)")
    return found


def test_corner_t_passes(unzip_binary):
    assert CORNER_ZIP.is_file(), (
        f"{CORNER_ZIP} missing — run tests/corner/regenerate.sh"
    )
    assert EXPECTED_T.is_file(), (
        f"{EXPECTED_T} missing — run tests/corner/regenerate.sh"
    )
    # Run from CORNER_DIR with relative path so the archive name matches
    # the oracle header line ("Archive:  corner.zip", not the absolute path).
    proc = subprocess.run(
        [unzip_binary, "-t", "corner.zip"],
        cwd=CORNER_DIR,
        capture_output=True,
        text=True,
    )
    expected = EXPECTED_T.read_text()
    assert proc.returncode == 0, (
        f"unzip -t exited {proc.returncode}\n"
        f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
    )
    assert proc.stdout == expected, (
        f"unzip -t stdout differs from expected.\n"
        f"--- expected ---\n{expected}\n--- got ---\n{proc.stdout}"
    )
