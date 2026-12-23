#!/bin/bash
# ScarabOS RP Nova. Launch only to download and stage this update for a manual restart.
set -eu
umask 077
test -d /storage/.config/scarab
exec > /storage/.config/scarab/ota-20261223-2.log 2>&1
exec python3 -I -u - 789d8ef711594a089e34dcad159de71a2f8f5d1ef5396c98adc2d5e2a742163b --stage <<'SCARAB_PYTHON'
import argparse
import datetime
import hashlib
from pathlib import Path
import re
import shutil
import tarfile

MIB = 1024**2


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def date_id(stamp):
    match = re.fullmatch(r"(?:v(\d{8})(?:\.([1-9]\d{0,3}))?-rpnova|(\d{8}))", stamp)
    require(match, "Unsupported version format")
    return datetime.datetime.strptime(match[1] or match[3], "%Y%m%d").date(), int(match[2] or 0)


def verify_package(path, sha):
    require(re.fullmatch(r"[0-9a-f]{64}", sha), "Supply the trusted SHA-256 of the inner .tar")
    prefix = "ScarabOS-ROCKNIX-SM8550-RPNova.aarch64-"
    require(path.name.startswith(prefix) and path.suffix == ".tar", "Wrong device or package format")
    version = date_id(path.stem[len(prefix):])
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(MIB), b""):
            h.update(block)
        require(h.hexdigest() == sha, "Archive SHA-256 mismatch")
        f.seek(0)
        sizes = {}
        root = path.stem + "/target/"
        names = {"SYSTEM", "KERNEL", "SYSTEM.md5", "KERNEL.md5"}
        with tarfile.open(fileobj=f, mode="r:") as tar:
            found = set()
            for item in tar:
                require(item.name not in found, "Duplicate archive member")
                found.add(item.name)
                if item.isdir() and item.name == root.rstrip("/"):
                    continue
                require(item.isreg() and item.name in {root + n for n in names}, "Unexpected archive member")
                require(0 < item.size <= 4096 * MIB, "Invalid payload size")
                if item.name.endswith(".md5"):
                    require(item.size <= 256, "Unexpected checksum size")
            for name in ("KERNEL", "SYSTEM"):
                payload = tar.getmember(root + name)
                sizes[name] = payload.size
                stream = tar.extractfile(payload)
                first = stream.read(64)
                if name == "SYSTEM":
                    require(first.startswith(b"hsqs"), "Expected SquashFS SYSTEM")
                # Legacy initramfs requires MD5 in addition to the trusted archive SHA-256.
                digest = hashlib.md5(first, usedforsecurity=False)
                if name == "KERNEL":
                    kernel_hash = hashlib.sha256(first)
                for block in iter(lambda: stream.read(MIB), b""):
                    digest.update(block)
                    if name == "KERNEL":
                        kernel_hash.update(block)
                expected = digest.hexdigest() + "  target/" + name
                actual = tar.extractfile(root + name + ".md5").read().decode("ascii").strip()
                require(expected == actual, "Bad internal checksum for " + name)
    return version, sizes, kernel_hash.hexdigest()


def check_device(version, sizes, kernel_sha, storage=Path("/storage"), flash=Path("/flash"),
                 etc=Path("/etc"), model=Path("/proc/device-tree/model")):
    name = model.read_text().rstrip("\x00\r\n").lower()
    require(name == "retroid pocket nova", "Not a Retroid Pocket Nova")
    fields = {}
    for name in ("os-release", "scarab-release"):
        for line in (etc / name).read_text().splitlines():
            key, _, val = line.partition("=")
            fields[key] = val.strip('"')
    require(fields.get("ID") == "scarabos" and fields.get("HW_DEVICE") == "SM8550"
            and fields.get("HW_ARCH") == "aarch64", "Unexpected OS, platform or architecture")
    require(date_id(fields["SCARAB_TAG"]) < version, "Same or older build")
    require(storage.is_mount() and flash.is_mount(), "Missing flash or storage mount")
    pending = storage / ".update"
    if pending.exists():
        require(not any(p.name in (".tmp", ".nocheck", ".nocompat", "SYSTEM", "KERNEL") or
                        p.name.endswith((".tar", ".img", ".img.gz")) for p in pending.iterdir()),
                "An update or recovery is already pending")
    require(shutil.disk_usage(storage).free >= sum(sizes.values()) + 128*MIB,
            "Insufficient extraction space on storage")
    boot = (flash / "loader/entries/rocknix.conf").read_text()
    match = re.search(r"(?im)^\s*linux\s+(\S+)", boot)
    require(match and match[1].replace("\\", "/") in ("/KERNEL", "KERNEL")
            and "boot=LABEL=ROCKNIX" in boot.split(), "Unexpected boot configuration")
    require((flash / "dtbs/qcs8550-retroidpocket-rpnova.dtb").is_file(),
            "Missing Nova device tree")
    with (flash / "KERNEL").open("rb") as installed:
        actual = hashlib.sha256()
        for block in iter(lambda: installed.read(MIB), b""):
            actual.update(block)
    require(actual.hexdigest() == kernel_sha, "Different kernel base. Stop before staging.")
    free = shutil.disk_usage(flash).free
    for name in ("KERNEL", "SYSTEM"):
        file = flash / name
        require(file.is_file(), "Missing current " + name)
        free += file.stat().st_size - sizes[name]
        require(free >= 16*MIB, "Insufficient space on flash for " + name)


import argparse
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile

verifier = globals()
TAG = "v20261223.2-rpnova"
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
    model = Path("/proc/device-tree/model").read_text().rstrip("\x00\n").lower()
    require(model == "retroid pocket nova", "Unsupported device")
    require(Path("/etc/scarab-release").is_file(), "Not ScarabOS")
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

SCARAB_PYTHON
