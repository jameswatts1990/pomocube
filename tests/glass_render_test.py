#!/usr/bin/env python3
"""Draw every screen on the host, in both text sizes, and check the frames.

Copies the sketch and the stand-ins in tests/glass_render/stub into a scratch
folder, compiles AppController.cpp there with the host C++ compiler, and runs
it. The copy is the point: AppController.cpp includes "BoardHardware.h" in
quotes, which finds the real header beside it before any include path, so the
stand-ins can only win from a folder where the real one is absent.

See tests/glass_render/glass_render_test.cpp for what is checked and why.

Usage:
    python tests/glass_render_test.py            # check
    python tests/glass_render_test.py --images out/   # also write each frame

CXX chooses the compiler; otherwise g++, then clang++.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SKETCH = ROOT / "ESP32_S3_Pomodoro"
HERE = ROOT / "tests" / "glass_render"
# The sketch files the controller needs. Everything else it reaches - the board,
# the network, the history store - is a stand-in from stub/.
SKETCH_FILES = ["AppController.cpp", "AppController.h", "AppTypes.h",
                "CoreLogic.h", "Theme.h", "FirmwareInfo.h", "ConfigStore.h",
                "ConfigStore.cpp", "MarkArt.h", "LifeArt.h"]


def compiler():
    for name in (os.environ.get("CXX"), "g++", "clang++"):
        if name and shutil.which(name):
            return name
    raise SystemExit("No host C++ compiler found (g++ or clang++). Set CXX.")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--images", help="folder to write each frame to, as PPM")
    args = parser.parse_args()

    cxx = compiler()
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        for name in SKETCH_FILES + [p.name for p in SKETCH.glob("FontNunito*.h")] + [
                p.name for p in SKETCH.glob("Core*.h") if p.name != "CoreLogic.h"]:
            shutil.copy(SKETCH / name, work / name)
        for stub in (HERE / "stub").iterdir():
            shutil.copy(stub, work / stub.name)
        shutil.copy(HERE / "glass_render_test.cpp", work / "glass_render_test.cpp")
        exe = work / "glass_render_test"
        flags = ["-std=c++17", "-O1", "-w", "-I", str(work)]
        for source in ("glass_render_test.cpp", "ConfigStore.cpp"):
            result = subprocess.run([cxx] + flags + ["-c", source, "-o", source + ".o"],
                                    cwd=work)
            if result.returncode:
                return result.returncode
        result = subprocess.run([cxx, "glass_render_test.cpp.o", "ConfigStore.cpp.o",
                                 "-o", str(exe)], cwd=work)
        if result.returncode:
            return result.returncode
        command = [str(exe)]
        if args.images:
            Path(args.images).mkdir(parents=True, exist_ok=True)
            command.append(str(Path(args.images).resolve()))
        return subprocess.run(command).returncode


if __name__ == "__main__":
    sys.exit(main())
