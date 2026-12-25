#!/usr/bin/env python3
"""Draws the hard backgrounds of tst_backdrop_measure (no downloaded images).

Writes 640x360 PNGs beside this script and, when ffmpeg is on the path, a two
second video of the dark rays. Everything here is made by this script, so it
is under the project's own licence. Only the standard library is used.

    python3 make_backdrops.py
"""
import math
import pathlib
import random
import shutil
import struct
import subprocess
import zlib

W, H = 960, 540  # the drawing's own units
OUT_W, OUT_H = 640, 360  # the files (under 200 KB each)
HERE = pathlib.Path(__file__).resolve().parent


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def noise(seed, size):
    """Smooth value noise 0..1 with cells of `size` pixels."""
    rng = random.Random(seed)
    grid = [[rng.random() for _ in range(W // size + 2)] for _ in range(H // size + 2)]

    def at(x, y):
        gx, gy = x / size, y / size
        ix, iy = int(gx), int(gy)
        fx, fy = gx - ix, gy - iy
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        top = grid[iy][ix] * (1 - fx) + grid[iy][ix + 1] * fx
        bottom = grid[iy + 1][ix] * (1 - fx) + grid[iy + 1][ix + 1] * fx
        return top * (1 - fy) + bottom * fy

    return at


def save(name, pixel):
    raw = bytearray()
    for row in range(OUT_H):
        raw.append(0)
        y = row * H // OUT_H
        for column in range(OUT_W):
            x = column * W // OUT_W
            raw.extend(min(255, max(0, int(round(c / 4.0))) * 4) for c in pixel(x, y))  # steps of 4: small files

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", OUT_W, OUT_H, 8, 2, 0, 0, 0)
    (HERE / name).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                              + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def dark_rays(x, y):
    # Narrow bright rays fanning down from above, on a dark blue.
    base = mix((6, 9, 20), (14, 16, 30), y / H)
    angle = math.atan2(y + 140, x - W * 0.55)
    ray = max(0.0, math.cos(angle * 17)) ** 6
    fade = 1.0 - 0.45 * y / H
    return mix(base, (255, 240, 205), ray * fade)


cloud = noise(3, 90)
fine = noise(4, 28)


def cross_glow(x, y):
    # A purple and blue sky, a bright glow and a white cross with a dark edge.
    sky = mix((38, 22, 92), (96, 40, 128), y / H)
    sky = mix(sky, (44, 80, 190), (cloud(x, y) - 0.45) * 2.4)
    sky = mix(sky, (190, 120, 200), (fine(x, y) - 0.62) * 2.6)
    cx, cy = W * 0.5, H * 0.42
    glow = math.exp(-(((x - cx) / 210.0) ** 2 + ((y - cy) / 170.0) ** 2))
    colour = mix(sky, (255, 244, 225), glow * 1.15)
    upright = abs(x - cx) - 17, abs(y - H * 0.52) - 190
    bar = abs(x - cx) - 100, abs(y - H * 0.38) - 17
    edge = min(max(upright), max(bar))
    if edge <= 0:
        return (255, 255, 255)
    if edge <= 7:
        return (24, 12, 40)
    return colour


big = noise(7, 170)
small = noise(8, 45)


def white_sky(x, y):
    sky = mix((188, 214, 245), (226, 238, 252), y / H)
    return mix(sky, (255, 255, 255), (big(x, y) * 0.75 + small(x, y) * 0.25 - 0.32) * 2.6)


def fireworks_points():
    rng = random.Random(11)
    points = {}
    tints = [(255, 236, 170), (255, 190, 200), (190, 225, 255), (215, 255, 215), (255, 255, 255)]
    bursts = []
    for _ in range(18):
        cx, cy = rng.uniform(60, W - 60), rng.uniform(40, H - 40)
        tint = rng.choice(tints)
        bursts.append((cx, cy, tint))
        for spoke in range(26):
            a = spoke * math.tau / 26 + rng.uniform(-0.08, 0.08)
            length = rng.uniform(55, 125)
            for k in range(2, 17):
                px, py = int(cx + math.cos(a) * length * k / 16), int(cy + math.sin(a) * length * k / 16)
                r = 5 if k > 13 else 3
                for dy in range(-r, r + 1):
                    for dx in range(-r, r + 1):
                        if dx * dx + dy * dy <= r * r:
                            points[(px + dx, py + dy)] = tint
    return points, bursts


sparks, bursts = fireworks_points()


def fireworks(x, y):
    if (x, y) in sparks:
        return sparks[(x, y)]
    colour = mix((5, 5, 14), (16, 10, 26), y / H)
    for cx, cy, tint in bursts:  # the flash at each burst's heart
        d = (x - cx) ** 2 + (y - cy) ** 2
        if d < 3600:
            colour = mix(colour, tint, math.exp(-d / 700.0))
    return colour


def plain_dark(x, y):
    return mix((10, 14, 28), (34, 22, 48), (x / W + y / H) / 2)


def main():
    for name, pixel in [("dark-rays.png", dark_rays), ("cross-glow.png", cross_glow),
                        ("white-sky.png", white_sky), ("fireworks.png", fireworks),
                        ("plain-dark.png", plain_dark)]:
        save(name, pixel)
    if shutil.which("ffmpeg"):
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-loop", "1", "-i", str(HERE / "dark-rays.png"),
                        "-t", "2", "-r", "10", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "30",
                        "-movflags", "+faststart", str(HERE / "dark-rays.mp4")], check=True)


if __name__ == "__main__":
    main()
