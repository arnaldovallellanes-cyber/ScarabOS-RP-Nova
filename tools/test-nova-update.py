#!/usr/bin/env python3
"""Small, offline fixtures for the read-only candidate checker."""
from pathlib import Path
import hashlib
import io
import runpy
import tarfile
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

api = runpy.run_path(str(Path(__file__).with_name("verify-nova-update.py")))


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.archive = self.root / "ScarabOS-ROCKNIX-SM8550-RPNova.aarch64-20261223.tar"

    def make(self, wrong=False, extra=False):
        with tarfile.open(self.archive, "w") as tar:
            def add(name, data):
                info = tarfile.TarInfo(self.archive.stem + "/target/" + name)
                info.size = len(data)
                tar.addfile(info, io.BytesIO(data))
            for name, data in (("KERNEL", b"kernel"), ("SYSTEM", b"hsqs" + bytes(50000))):
                add(name, data)
                md5 = hashlib.md5(data, usedforsecurity=False).hexdigest()
                if wrong:
                    md5 = "0"*32
                add(name + ".md5", f"{md5}  target/{name}\n".encode())
            if extra:
                add("../surprise", b"extra")
        return hashlib.sha256(self.archive.read_bytes()).hexdigest()

    def test_missing_distribution(self):
        self.archive = self.root / self.archive.name.replace("ROCKNIX-", "")
        with self.assertRaisesRegex(ValueError, "Wrong device"):
            api["verify_package"](self.archive, self.make())

    def test_valid(self):
        version, sizes, kernel_sha = api["verify_package"](self.archive, self.make())
        self.assertEqual(str(version[0]), "2026-12-23")
        assert api["date_id"]("v20261223.1-rpnova") > version
        self.assertEqual(sizes["SYSTEM"], 50004)

    def test_corrupt(self):
        self.make()
        for digest in ("a"*64, self.make(wrong=True)):
            with self.assertRaises(ValueError):
                api["verify_package"](self.archive, digest)

    def test_extra(self):
        with self.assertRaises(ValueError):
            api["verify_package"](self.archive, self.make(extra=True))

    def test_device(self):
        version, sizes, kernel_sha = api["verify_package"](self.archive, self.make())
        r = self.root
        (r/"loader/entries").mkdir(parents=True)
        (r/"loader/entries/rocknix.conf").write_text("linux /KERNEL\noptions boot=LABEL=ROCKNIX quiet\n")
        (r/"os-release").write_text("ID=scarabos\nHW_DEVICE=SM8550\nHW_ARCH=aarch64\n")
        (r/"scarab-release").write_text("SCARAB_TAG=v20261222-rpnova\n")
        for name in ("KERNEL","SYSTEM"):
            (r/name).write_bytes(b"old")
        (r/"dtbs").mkdir()
        (r/"dtbs/qcs8550-retroidpocket-rpnova.dtb").touch()
        (r/"KERNEL").write_bytes(b"kernel")
        (r/"model").write_text("Retroid Pocket Nova\x00")
        def check():
            api["check_device"](version, sizes, kernel_sha, r, r, r, r/"model")
        with patch.object(Path, "is_mount", return_value=True), patch("shutil.disk_usage") as usage:
            usage.return_value = SimpleNamespace(free=1)
            with self.assertRaises(ValueError):
                check()
            usage.return_value = SimpleNamespace(free=1<<30)
            check()
            (r/"KERNEL").write_bytes(b"newest")
            with self.assertRaisesRegex(ValueError, "Different kernel"):
                check()
            (r/"KERNEL").write_bytes(b"kernel")
            (r/".update").mkdir()
            for flag in (".nocheck", ".nocompat"):
                (r/".update"/flag).touch()
                with self.assertRaisesRegex(ValueError, "pending"):
                    check()
                (r/".update"/flag).unlink()
            (r/".update/old.tar").touch()
            with self.assertRaises(ValueError):
                check()
            (r/".update/old.tar").unlink()
            (r/"scarab-release").write_text("SCARAB_TAG=v20261223-rpnova\n")
            with self.assertRaises(ValueError):
                check()
            (r/"scarab-release").write_text("SCARAB_TAG=v20261222-rpnova\n")
            (r/"model").write_text("Retroid Pocket Other")
            with self.assertRaises(ValueError):
                check()


if __name__ == "__main__":
    unittest.main()
