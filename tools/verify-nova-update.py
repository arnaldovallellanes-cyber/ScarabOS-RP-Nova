#!/usr/bin/env python3
"""Read-only RP Nova preflight. Never extract, stage, reboot or touch boot slots."""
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("sha256")
    parser.add_argument("--archive-only", action="store_true")
    args = parser.parse_args()
    try:
        version, sizes, kernel_sha = verify_package(args.archive, args.sha256)
        print("Archive verified", version, sizes, "Kernel SHA256", kernel_sha)
        if not args.archive_only:
            check_device(version, sizes, kernel_sha)
            print("Device and space checks passed. Nothing staged.")
    except (ValueError, OSError, KeyError, tarfile.TarError) as error:
        raise SystemExit("STOP: " + str(error))
