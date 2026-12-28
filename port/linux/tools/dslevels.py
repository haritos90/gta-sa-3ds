#!/usr/bin/env python3
"""The port's side of dslevels.cpp (#4651, #4735): builds dslevels on port/linux/audio/dsound_openal.cpp, runs it on
OpenAL Soft's wave writer and measures each case in the written wave, as dslevels.exe measures Windows' output.

usage: dslevels.py BUILD_DIR   (in `nix-shell --pure nix/linux-port-shell.nix`; BUILD_DIR: where it builds and writes)

Each case is found by its onset (the first 10 ms block above -60 dBFS after silence) and measured 0.35-0.95 s after
it, the window dslevels.exe takes. Prints the cases in dslevels.cpp's order with each channel's level in dBFS and
relative to the source's -30 dBFS.
"""
import math
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ROOT = os.path.dirname(ROOT)
CASES = ["2d", "ahead-10m", "right-10m", "left-10m", "behind-10m", "right-1m", "ahead-100m", "right-45-10m",
         "right-22-10m", "right-67-10m", "right-135-10m", "up-10m", "right-up-45-10m", "right-0.5m", "right-1.5m",
         "right-2m", "right-4m", "right-45-1m", "right-45-2m", "right-up-10-10m", "right-up-30-10m", "right-up-60-10m",
         "right-up-80-10m", "right-45-up-45-10m", "right-up-45-2m", "right-down-45-10m", "left-2m", "right-135-1m",
         "at-listener"]


def build(out):
    cflags = subprocess.run(["pkg-config", "--cflags", "openal"], capture_output=True, text=True).stdout.split()
    libs = subprocess.run(["pkg-config", "--libs", "openal"], capture_output=True, text=True).stdout.split()
    al = [f.replace("/AL", "") for f in cflags if f.startswith("-I")]
    exe = os.path.join(out, "dslevels")
    linux = os.path.join(ROOT, "port", "linux")
    subprocess.run(["clang++", "-m32", "-O1", "-msse2", "-mfpmath=sse", "-fsigned-char", "-std=gnu++17",
                    "-fno-exceptions", "-fno-rtti", "-Wno-narrowing", "-w", "-DPLATFORM_LINUX",
                    "-D_GNU_SOURCE=1", "-isystem", os.path.join(linux, "include"), "-include",
                    os.path.join(linux, "include", "gtasa_linux_compat.h"), *cflags, *al,
                    f"-I{ROOT}/src", "-o", exe, os.path.join(HERE, "dslevels.cpp"),
                    os.path.join(linux, "audio", "dsound_openal.cpp"), *libs, "-lpthread", "-lm"], check=True)
    return exe


def main():
    out = os.path.abspath(sys.argv[1])
    os.makedirs(out, exist_ok=True)
    exe = build(out)
    wave = os.path.join(out, "dslevels.wav")
    conf = os.path.join(out, "alsoft.conf")
    with open(conf, "w") as f:
        f.write(f"[general]\nfrequency = 48000\nchannels = stereo\nsample-type = float32\n[wave]\nfile = {wave}\n")
    env = dict(os.environ, ALSOFT_CONF=conf, ALSOFT_DRIVERS="wave")
    print(subprocess.run([exe], env=env, capture_output=True, text=True).stdout.strip())
    with open(wave, "rb") as f:
        data = f.read()
    at = data.find(b"data") + 8
    rate, frames = 48000, (len(data) - at) // 8
    samples = struct.unpack(f"<{frames * 2}f", data[at:at + frames * 8])
    block = rate // 100
    level = [sum(v * v for v in samples[b * block * 2:(b + 1) * block * 2]) / (block * 2) for b in range(frames // block)]
    onsets = []
    silent = True
    for b, e in enumerate(level):
        loud = e > 1e-6
        if loud and silent:
            onsets.append(b * block)
        silent = not loud and (silent or all(x <= 1e-6 for x in level[b:b + 5]))
    print("case L_dBFS R_dBFS L_rel R_rel")
    for name, start in zip(CASES, onsets):
        a, b = start + int(0.35 * rate), start + int(0.95 * rate)
        sums = [sum(samples[i * 2 + c] ** 2 for i in range(a, b)) / (b - a) for c in (0, 1)]
        db = [10 * math.log10(s + 1e-20) for s in sums]
        print(f"{name} {db[0]:.2f} {db[1]:.2f} {db[0] + 30:.2f} {db[1] + 30:.2f}")


main()
