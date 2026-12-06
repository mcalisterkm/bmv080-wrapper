#!/usr/bin/env python3
"""Build script for the bmv080-wrapper C extension.

The Bosch SDK is never committed to this repository. Each user builds locally
against their own copy of the SDK. Point BMV080_SDK_DIR at the unpacked SDK
root before building.

Optional: BMV080_ARCH=armv6|armv8_a|armv8_a_hf (auto-detected if unset)
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

from setuptools import Extension, setup
from setuptools.command.build_ext import build_ext

SDK_DIR = Path(os.environ.get("BMV080_SDK_DIR", "")).expanduser() if os.environ.get("BMV080_SDK_DIR") else None

ARCH_CANDIDATES = {
    "armv6": "raspberry_pi/armv6/arm-linux-gnueabihf-gcc/release",
    "armv8_a": "raspberry_pi/armv8_a/aarch64-linux-gnu-gcc/release",
    "armv8_a_hf": "raspberry_pi/armv8_a/arm-linux-gnueabihf-gcc/release",
}


def detect_arch():
    env = os.environ.get("BMV080_ARCH", "").strip().lower()
    if env:
        return env
    try:
        machine = subprocess.check_output(["uname", "-m"], text=True).strip()
    except Exception:
        machine = ""
    if machine.startswith("aarch64"):
        return "armv8_a"
    if machine.startswith("arm") or machine.startswith("armv7"):
        return "armv6"
    return "armv8_a"


arch = detect_arch()

rel = ARCH_CANDIDATES.get(arch)

ext_kwargs = {
    "name": "bmv080_wrapper._bmv080_wrapper",
    "sources": ["src/bmv080_wrapper/_bmv080_wrapper.c"],
    "include_dirs": ["src/bmv080_wrapper"],
    "language": "c",
    # NOTE: do NOT statically link the SDK. Build and run against the
    # user's local .so files.
}

if SDK_DIR is not None:
    if not SDK_DIR.is_dir():
        print(f"error: BMV080_SDK_DIR is not a directory: {SDK_DIR}", file=sys.stderr)
        sys.exit(1)
    inc_dir = SDK_DIR / "api" / "inc"
    if not inc_dir.exists():
        print(f"error: {inc_dir} does not exist", file=sys.stderr)
        sys.exit(1)
    for header in ("bmv080.h", "bmv080_defs.h"):
        if not (inc_dir / header).is_file():
            print(f"error: SDK header {header} not found in {inc_dir}", file=sys.stderr)
            sys.exit(1)
    if rel is None:
        print(f"error: unsupported BMV080_ARCH '{arch}'", file=sys.stderr)
        sys.exit(1)
    lib_dir = SDK_DIR / "api" / "lib" / rel
    if not lib_dir.exists():
        print(f"error: {lib_dir} does not exist", file=sys.stderr)
        sys.exit(1)
    bmv080_lib = lib_dir / "lib_bmv080.so"
    postproc_lib = lib_dir / "lib_postProcessor.so"
    if not bmv080_lib.exists() or not postproc_lib.exists():
        print(f"error: lib_bmv080.so and lib_postProcessor.so must exist in {lib_dir}", file=sys.stderr)
        sys.exit(1)

    ext_kwargs["include_dirs"].append(str(inc_dir))
    ext_kwargs["library_dirs"] = [str(lib_dir)]
    # Keep both as direct dependencies so $ORIGIN also resolves postProcessor.
    ext_kwargs["extra_link_args"] = [
        "-Wl,--no-as-needed",
        "-l:lib_bmv080.so",
        "-l:lib_postProcessor.so",
        "-Wl,--as-needed",
        "-Wl,-rpath,$ORIGIN",
    ]


class BuildExt(build_ext):
    def run(self):
        if SDK_DIR is None:
            raise RuntimeError("BMV080_SDK_DIR must point to the unpacked Bosch SDK")
        super().run()
        package_dir = Path(self.get_ext_fullpath("bmv080_wrapper._bmv080_wrapper")).parent
        package_dir.mkdir(parents=True, exist_ok=True)
        for so in ("lib_bmv080.so", "lib_postProcessor.so"):
            shutil.copy2(lib_dir / so, package_dir / so)


setup(
    ext_modules=[Extension(**ext_kwargs)],
    cmdclass={"build_ext": BuildExt},
)
