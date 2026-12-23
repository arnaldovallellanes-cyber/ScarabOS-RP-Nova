#!/usr/bin/env python3
"""Download, verify and optionally stage a single pinned ScarabOS release. No reboot."""
import argparse
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile

verifier = runpy.run_path(str(Path(__file__).with_name("verify-nova-update.py")))
TAG = "v20261223.3-rpnova"
NAME = "ScarabOS-ROCKNIX-SM8550-RPNova.aarch64-" + TAG + ".tar"
URL = "https://github.com/arnaldovallellanes-cyber/ScarabOS-RP-Nova/releases/download/" + TAG + "/" + NAME


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sha256", help="Trusted SHA-256 of the release tar")
    parser.add_argument("--stage", action="store_true", help="Prepare the next manual reboot")
    args = parser.parse_args()
    root = Path("/storage")
    if not root.is_mount() or not Path("/flash").is_mount():
        raise SystemExit("Missing ScarabOS mounts")
    if shutil.disk_usage(root).free < 4 * 1024**3:
        raise SystemExit("Need 4 GiB free on /storage")
    pending = root / ".update"
    if pending.is_symlink() or (pending.exists() and any(pending.iterdir())):
        raise SystemExit("Check existing .update contents first")
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        archive = Path(tmp) / NAME
        subprocess.run(["curl", "--proto", "=https", "--proto-redir", "=https",
                        "-fL", "--retry", "2", "--max-time", "1800",
                        "-o", str(archive), URL], check=True)
        version, sizes, kernel = verifier["verify_package"](archive, args.sha256)
        verifier["check_device"](version, sizes, kernel)
        print("Nova, kernel, version, storage and package verified.")
        if not args.stage:
            print("Dry run only. Download will be discarded.")
            return
        pending.mkdir(exist_ok=True)
        if pending.is_symlink() or any(pending.iterdir()):
            raise SystemExit("Update directory changed. Nothing staged.")
        with archive.open("rb") as f:
            os.fsync(f.fileno())
        os.link(archive, pending / NAME)
        os.sync()
        print("Staged", NAME, "for the next manual restart.")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as exc:
        raise SystemExit("STOP: " + str(exc))
