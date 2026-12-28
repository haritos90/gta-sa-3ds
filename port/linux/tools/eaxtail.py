#!/usr/bin/env python3
"""The reverb's tail through the port's EAX on EFX (#4923): builds eaxtail.cpp on ROOT's
port/linux/audio/dsound_openal.cpp, plays each case on OpenAL Soft's wave writer and measures the written wave in 5 ms
blocks.

usage: eaxtail.py ROOT OUTDIR CASE...   (in `nix-shell --pure nix/linux-port-shell.nix`)
  CASE = name:environment:room_mB:source_room_mB:x:y:z:jitter_m:pattern[:eax0]
  the game's camera-relative position (+x right, +y ahead), pattern 0 still, 1 random jitter a frame, 2 a running
  bob; eax0 runs with GTASA_PORT_EAX=0. Example: c3-room1000:2:-1000:0:0:3:0:0.15:2

Per case, the voice's syllables (180 ms on, 80 ms off) give the direct sound's L-R median and the gaps (blocks within
40 dB of the direct sound) their level against it, the blocks more than 3 dB to one side and the side changes.
Environment: EAXTAIL_SHORT=1 prints only that line; EAXTAIL_BLOCKS=N lists the first N blocks; EAXTAIL_BURST=1 plays
a 50 ms noise burst instead and EAXTAIL_CORR=1 prints its tail's L/R correlation.
"""
import math, os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def build(root, out):
    cflags = subprocess.run(["pkg-config", "--cflags", "openal"], capture_output=True, text=True).stdout.split()
    libs = subprocess.run(["pkg-config", "--libs", "openal"], capture_output=True, text=True).stdout.split()
    al = [f.replace("/AL", "") for f in cflags if f.startswith("-I")]
    linux = os.path.join(root, "port", "linux")
    exe = os.path.join(out, "eaxtail")
    subprocess.run(["clang++", "-m32", "-O1", "-msse2", "-mfpmath=sse", "-fsigned-char", "-std=gnu++17",
                    "-fno-exceptions", "-fno-rtti", "-w", "-DPLATFORM_LINUX",
                    "-D_GNU_SOURCE=1", "-isystem", os.path.join(linux, "include"), "-include",
                    os.path.join(linux, "include", "gtasa_linux_compat.h"), *cflags, *al, f"-I{root}/src", "-o", exe,
                    os.path.join(HERE, "eaxtail.cpp"), os.path.join(linux, "audio", "dsound_openal.cpp"), *libs,
                    "-lpthread", "-lm"], check=True)
    return exe


def db(e):
    return 10 * math.log10(e + 1e-12)


def run(exe, out, spec):
    parts = spec.split(":")
    name, args = parts[0], parts[1:9]
    eax0 = len(parts) > 9 and parts[9] == "eax0"
    wave = os.path.join(out, name + ".wav")
    conf = os.path.join(out, name + ".conf")
    with open(conf, "w") as f:
        f.write(f"[general]\nfrequency = 48000\nchannels = stereo\nsample-type = float32\n[wave]\nfile = {wave}\n")
    env = dict(os.environ, ALSOFT_CONF=conf, ALSOFT_DRIVERS="wave")
    if eax0:
        env["GTASA_PORT_EAX"] = "0"
    subprocess.run([exe, *args, "1.0"], env=env, capture_output=True)
    with open(wave, "rb") as f:
        data = f.read()
    os.remove(wave)
    os.remove(conf)
    at = data.find(b"data") + 8
    frames = (len(data) - at) // 8
    s = struct.unpack(f"<{frames * 2}f", data[at:at + frames * 8])
    blk = 240  # 5 ms
    if os.environ.get("EAXTAIL_CORR"):
        on = next(i for i in range(frames) if abs(s[i*2]) + abs(s[i*2+1]) > 1e-4)
        a, b = on + int(0.06 * 48000), on + int(0.6 * 48000)
        sl = sum(s[i*2]*s[i*2] for i in range(a, b)); sr = sum(s[i*2+1]**2 for i in range(a, b))
        slr = sum(s[i*2]*s[i*2+1] for i in range(a, b))
        print(f"{name:24s} tail L/R correlation {slr/(sl*sr)**0.5:5.2f}, level {db((sl+sr)/2/(b-a)):6.1f} dB")
        return
    rows = []
    for b in range(frames // blk):
        l = sum(s[i * 2] ** 2 for i in range(b * blk, (b + 1) * blk)) / blk
        r = sum(s[i * 2 + 1] ** 2 for i in range(b * blk, (b + 1) * blk)) / blk
        rows.append((l, r))
    onset = next(i for i, (l, r) in enumerate(rows) if l + r > 1e-7)
    rows = rows[onset:onset + int(2.4 / 0.005)]
    # summary: direct part (first 1.0 s, blocks with energy) and tail (1.05-2.4 s)
    def summ(sel):
        sel = [x for x in sel if x[0] + x[1] > 1e-9]
        if not sel:
            return "silent"
        d = [db(l) - db(r) for l, r in sel]
        L = db(sum(x[0] for x in sel) / len(sel)); R = db(sum(x[1] for x in sel) / len(sel))
        flips = sum(1 for a, b in zip(d, d[1:]) if (a > 1) != (b > 1) or (a < -1) != (b < -1))
        return (f"L {L:6.1f} R {R:6.1f} dB; L-R per block min {min(d):6.1f} max {max(d):6.1f} "
                f"sd {(sum((v - sum(d)/len(d))**2 for v in d)/len(d))**0.5:4.1f}; sign changes {flips}")
    head, tail = rows[:200], rows[210:]
    # direct while a syllable plays: syllable centres (on 0-0.18 of each 0.26 s)
    gaps = [rows[i] for i in range(200) if (i * 0.005) % 0.26 > 0.19]
    mids = [rows[i] for i in range(200) if 0.04 < (i * 0.005) % 0.26 < 0.14]
    gapb = [rows[i] for i in list(range(200)) + list(range(200, 260)) if (i * 0.005) % 0.26 > 0.185 or i >= 200]
    on_lvl = db(sum(l + r for l, r in mids) / len(mids))
    gapb = [x for x in gapb if db(x[0] + x[1]) > on_lvl - 40]
    mid_d = sorted(db(l) - db(r) for l, r in mids)
    states = []
    for l, r in gapb:
        d = db(l) - db(r)
        states.append(1 if d > 3 else -1 if d < -3 else 0)
    nz = [v for v in states if v]
    flips = sum(1 for a, b in zip(nz, nz[1:]) if a != b)
    gl = db(sum(l + r for l, r in gapb) / len(gapb)) - on_lvl if gapb else -99
    print(f"{name:24s} direct L-R median {mid_d[len(mid_d)//2]:6.1f} (min {mid_d[0]:6.1f}); gaps {len(gapb):3d} blocks at {gl:6.1f} dB to direct: "
          f"left>3dB {states.count(1):3d} right>3dB {states.count(-1):3d} side flips {flips:3d}")
    if os.environ.get("EAXTAIL_SHORT"):
        return
    print(f"{name:28s} on : {summ(head)}")
    print(f"{'':28s} gap: {summ(gaps)}")
    print(f"{'':28s} tail: {summ(tail)}")
    if os.environ.get("EAXTAIL_BURST"):
        t = [r for r in rows[10:120]]
        d = [db(l) - db(r) for l, r in t if l + r > 1e-10]
        ttl = [db(l+r) for l, r in t]
        # runs of 4+ blocks (20 ms) with |L-R| > 4 dB
        run = best = 0
        for v in d:
            run = run + 1 if abs(v) > 4 else 0
            best = max(best, run)
        dir_ = rows[2]
        print(f"{'':28s} burst tail 50-600 ms: level {db(sum(l+r for l,r in t)/len(t)/2):6.1f} dB (direct {db((dir_[0]+dir_[1])/2):6.1f}), L-R sd {(sum(v*v for v in d)/len(d))**0.5:4.1f} max |L-R| {max(abs(v) for v in d):4.1f}, longest >4dB run {best*5} ms")
    if os.environ.get("EAXTAIL_BLOCKS"):
        for i, (l, r) in enumerate(rows[:int(os.environ['EAXTAIL_BLOCKS'])]):
            print(f"   {i*5:5d} ms L {db(l):6.1f} R {db(r):6.1f}  L-R {db(l)-db(r):6.1f}")


def main():
    root, out = sys.argv[1], os.path.abspath(sys.argv[2])
    os.makedirs(out, exist_ok=True)
    exe = build(root, out)
    for spec in sys.argv[3:]:
        run(exe, out, spec)


main()
