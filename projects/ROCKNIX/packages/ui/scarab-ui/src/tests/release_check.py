"""Exercise the embedded release checker offline with synthetic GitHub responses."""
import json
import os
from pathlib import Path
import subprocess
import sys

script = (Path(__file__).resolve().parents[2] / "sources/scarab-hwctl").read_text()
source = script.split("<<'PYEOF'\n")[-1].split("\nPYEOF")[0]
tag = "v20261223-rpnova"
image = "ScarabOS-SM8550-RPNova.aarch64-" + tag + ".img.gz"


def check(current="20261222", release=tag, name=image, checksum=True, **extra):
    assets = [{"name": name, "size": 1048576}] if name else []
    if checksum and name:
        assets.append({"name": name + ".sha256", "size": 100})
    data = dict(tag_name=release, assets=assets, **extra)
    output = subprocess.check_output(
        [sys.executable, "-", current], input=source, text=True,
        env=dict(os.environ, SCARAB_JSON=json.dumps(data)))
    return dict(line.split("=", 1) for line in output.splitlines())


rev = "v20261223.1-rpnova"
rev_image = "ScarabOS-ROCKNIX-SM8550-RPNova.aarch64-" + rev + ".img.gz"
assert check(current=tag, release=rev, name=rev_image)["AVAILABLE"] == "1"
assert check(current=rev, release=rev, name=rev_image)["AVAILABLE"] == "0"
assert check(current=rev)["AVAILABLE"] == "0"
assert check()["AVAILABLE"] == "1"
assert check(name=image.replace(tag, "20261223"))["AVAILABLE"] == "1"
assert check(current=tag)["AVAILABLE"] == "0"
assert check(current="v20261224-rpnova")["AVAILABLE"] == "0"
assert check(name="other-device.img.gz")["STATUS"] == "NO_COMPATIBLE_IMAGE"
assert check(name=None)["STATUS"] == "NO_COMPATIBLE_IMAGE"
assert check(checksum=False)["STATUS"] == "NO_COMPATIBLE_IMAGE"
assert check(release="v20261399-rpnova")["STATUS"] == "INVALID_RELEASE"
assert check(current="unknown")["STATUS"] == "INVALID_RELEASE"
assert check(prerelease=True)["STATUS"] == "INVALID_RELEASE"
assert "DISABLED_FULL_DISK_IMAGE" in script
print("Release checks passed")
