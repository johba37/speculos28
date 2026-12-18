"""Verify the installed preview using public ERC-8499 test data only."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", default="stax",
                        choices=["stax", "flex", "nanosp", "nanox", "apex_p"])
    args = parser.parse_args()
    if not shutil.which("qemu-arm-static"):
        sys.exit("Install qemu-user-static and check that qemu-arm-static is on PATH.")
    probe = Path(__file__).with_name("probe.elf")
    cmd = [
        sys.executable, "-I", "-m", "speculos", "--display", "headless",
        "--api-port", "0", "--apdu-port", "0", "--model", args.model,
        "--apiLevel", "27", "--seed", "abandon " * 23 + "art", str(probe),
    ]
    try:
        test = subprocess.run(cmd, capture_output=True, text=True, timeout=30,
                              env={k: v for k, v in os.environ.items()
                                   if not k.startswith("SPECULOS_")})
    except subprocess.TimeoutExpired:
        sys.exit("FAIL: the test app did not exit within 30 seconds.")
    if test.returncode or "[*] exit called (0)" not in test.stderr:
        print(test.stderr, file=sys.stderr)
        sys.exit(f"FAIL: ERC-8499 probe did not complete successfully (exit {test.returncode}).")
    print(f"PASS: {args.model} API 27 matched the ERC-8499 ML-DSA-65 seed and account secret.")


if __name__ == "__main__":
    main()
