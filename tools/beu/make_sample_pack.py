#!/usr/bin/env python3
"""Generates the sample pack of the MugenA beat 'em up mode: beatemup/sample/ inside a game folder.

    python3 tools/beu/make_sample_pack.py <game folder> [--common1 <path to MUGEN's common1.cns>]

Everything is made here, from nothing: the sprites are rectangles and ellipses drawn in code (SFF v1.01 files with PCX
images), the sounds are synthesized tones (SND files), the text files are written from templates. No third-party art, sound
or character is used, so the pack can be shipped, changed and learned from without a license.

The output is a complete pack: one hero, two enemies (a thug and a boss that grabs), a breakable prop, two items (an apple
that heals, a bat that is a weapon), a stage with a walkable floor, two levels and a cinematic. Read docs/beatemup/GUIDE.md
for what every file is. The pack is deterministic: the same script always writes the same bytes.
"""
import math
import os
import struct
import sys
import wave
import io

PACK = "sample"

# ---------------------------------------------------------------------------------------------------------------- canvas

class Canvas:
    """An 8-bit picture. Color 0 is transparent."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = bytearray(w * h)

    def rect(self, x0, y0, x1, y1, c):
        x0, y0, x1, y1 = int(round(x0)), int(round(y0)), int(round(x1)), int(round(y1))
        for y in range(max(0, min(y0, y1)), min(self.h, max(y0, y1))):
            row = y * self.w
            for x in range(max(0, min(x0, x1)), min(self.w, max(x0, x1))):
                self.px[row + x] = c

    def ellipse(self, cx, cy, rx, ry, c):
        for y in range(max(0, int(cy - ry) - 1), min(self.h, int(cy + ry) + 2)):
            for x in range(max(0, int(cx - rx) - 1), min(self.w, int(cx + rx) + 2)):
                if ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1.0:
                    self.px[y * self.w + x] = c


def pcx_bytes(cv, palette):
    """PCX, 8 bits, run-length coded; `palette` (256 RGB tuples) is appended unless it is None."""
    bpl = cv.w + (cv.w & 1)
    out = bytearray()
    out += struct.pack("<BBBBHHHHHH", 10, 5, 1, 8, 0, 0, cv.w - 1, cv.h - 1, 72, 72)
    out += bytes(48)
    out += struct.pack("<BBHH", 0, 1, bpl, 1)
    out += bytes(58)
    for y in range(cv.h):
        line = bytes(cv.px[y * cv.w:(y + 1) * cv.w]) + bytes(bpl - cv.w)
        i = 0
        while i < len(line):
            v, run = line[i], 1
            while i + run < len(line) and line[i + run] == v and run < 63:
                run += 1
            if run > 1 or v >= 0xC0:
                out.append(0xC0 | run)
            out.append(v)
            i += run
    if palette is not None:
        out.append(12)
        for i in range(256):
            r, g, b = palette[i] if i < len(palette) else (0, 0, 0)
            out += bytes((r, g, b))
    return bytes(out)


def sff_bytes(sprites, palette):
    """SFF v1.01. sprites: list of (group, number, axis_x, axis_y, Canvas). The first image carries the palette, the rest use it."""
    header = bytearray(512)
    header[0:12] = b"ElecbyteSpr\0"
    struct.pack_into("<IiiII", header, 12, 0x01000100, len({s[0] for s in sprites}), len(sprites), 512, 32)
    header[0x20] = 1
    out = bytearray(header)
    for i, (group, number, ax, ay, cv) in enumerate(sprites):
        data = pcx_bytes(cv, palette if i == 0 else None)
        nxt = len(out) + 32 + len(data) if i + 1 < len(sprites) else 0
        sub = struct.pack("<IIhhhhHB", nxt, len(data), ax, ay, group, number, max(i - 1, 0), 0 if i == 0 else 1) + bytes(13)
        out += sub + data
    return bytes(out)


def snd_bytes(sounds):
    """SND: sounds is a list of (group, number, wav bytes)."""
    header = bytearray(512)
    header[0:12] = b"ElecbyteSnd\0"
    header[12:16] = bytes((0, 0, 0, 1))
    struct.pack_into("<ii", header, 16, len(sounds), 512)
    out = bytearray(header)
    for i, (group, number, wav) in enumerate(sounds):
        nxt = len(out) + 16 + len(wav) if i + 1 < len(sounds) else 0
        out += struct.pack("<iiii", nxt, len(wav), group, number) + wav
    return bytes(out)


def tone_wav(freq, ms, volume=0.5, sweep=0.0, noise=False, rate=22050):
    """A short synthesized sound: a tone that fades out, optionally gliding in pitch, optionally noisy."""
    n = int(rate * ms / 1000)
    seed = 12345
    frames = bytearray()
    phase = 0.0
    for i in range(n):
        t = i / n
        f = freq + sweep * t
        phase += 2 * math.pi * f / rate
        v = math.sin(phase)
        if noise:
            seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
            v = 0.6 * v + 0.4 * ((seed >> 16) / 16384.0 - 1.0)
        v *= volume * (1.0 - t)
        frames += struct.pack("<h", int(v * 32767))
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))
    return buf.getvalue()


SOUNDS = [(0, 0, tone_wav(520, 90, 0.4, -200)), (5, 0, tone_wav(180, 110, 0.6, -80, noise=True)), (6, 0, tone_wav(300, 80, 0.4))]

# ---------------------------------------------------------------------------------------------------------------- palettes

def make_palette(colors):
    pal = [(0, 0, 0)] * 256
    for i, c in enumerate(colors):
        pal[i] = c
    return pal

# index: 0 transparent, 1 skin, 2 shirt, 3 pants, 4 belt/dark, 5 shoes, 6 eye, 7 hair, 8 shirt shadow
HERO = make_palette([(0, 0, 0), (236, 190, 150), (40, 110, 220), (50, 60, 110), (240, 200, 40), (30, 30, 40), (255, 255, 255), (70, 40, 20), (25, 75, 160)])
THUG = make_palette([(0, 0, 0), (225, 170, 130), (200, 50, 50), (60, 60, 60), (30, 30, 30), (20, 20, 20), (255, 255, 255), (20, 20, 20), (140, 30, 30)])
BOSS = make_palette([(0, 0, 0), (200, 140, 110), (130, 50, 170), (40, 30, 60), (230, 160, 30), (20, 20, 20), (255, 255, 255), (200, 200, 200), (90, 30, 120)])

# ---------------------------------------------------------------------------------------------------------------- fighters

POSES = ["idle", "walk1", "walk2", "punch", "hurt", "down", "kick", "grab"]


def fighter(pose, k):
    """One pose of a fighter facing right, feet at the bottom center. `k` scales it (the boss is 1.4)."""
    W, H = int(80 * k), int(72 * k)
    cx, fy = W // 2, H - 2
    cv = Canvas(W, H)

    def R(x0, y0, x1, y1, c):  # x from the center, y up from the feet, in unscaled units
        cv.rect(cx + x0 * k, fy - y1 * k, cx + x1 * k, fy - y0 * k, c)

    def E(x, y, rx, ry, c):
        cv.ellipse(cx + x * k, fy - y * k, rx * k, ry * k, c)

    if pose == "down":
        R(-34, 0, -20, 8, 3)
        R(-22, 0, 6, 14, 2)
        R(-22, 0, 6, 4, 8)
        E(13, 8, 7, 7, 1)
        E(13, 10, 7, 4, 7)
        E(15, 9, 1.2, 1.2, 6)
        return cv
    lean = -3 if pose == "hurt" else 0
    lift = 3
    # legs
    if pose == "walk1":
        R(-9, 0, -3, 22, 3); R(-9, 0, -3, 4, 5); R(3, lift, 9, 22, 3); R(3, lift, 9, lift + 4, 5)
    elif pose == "walk2":
        R(3, 0, 9, 22, 3); R(3, 0, 9, 4, 5); R(-9, lift, -3, 22, 3); R(-9, lift, -3, lift + 4, 5)
    elif pose == "kick":
        R(-8, 0, -2, 22, 3); R(-8, 0, -2, 4, 5); R(0, 16, 28, 23, 3); R(24, 14, 32, 25, 5)
    else:
        R(-8, 0, -2, 22, 3); R(-8, 0, -2, 4, 5); R(2, 0, 8, 22, 3); R(2, 0, 8, 4, 5)
    # torso and belt
    R(-8 + lean, 22, 8 + lean, 44, 2)
    R(-8 + lean, 22, 0 + lean, 44, 8)
    R(-8 + lean, 22, 8 + lean, 26, 4)
    # arms
    if pose == "punch":
        R(-12, 28, -8, 40, 1); R(8, 33, 30, 39, 1); R(28, 31, 34, 41, 1)
    elif pose == "grab":
        R(8, 30, 26, 36, 1); R(8, 38, 26, 44, 1)
    elif pose == "hurt":
        R(-14, 26, -10, 40, 1); R(4, 30, 8, 42, 1)
    else:
        R(-12, 26, -8, 42, 1); R(8, 26, 12, 42, 1)
    # head
    E(lean * 1.6, 52, 7, 8, 1)
    E(lean * 1.6, 56, 7.5, 5, 7)
    E(lean * 1.6 + 3.5, 52, 1.3, 1.3, 6)
    return cv


def portrait(k=1.0):
    cv = Canvas(32, 32)
    cv.ellipse(16, 17, 12, 13, 1)
    cv.ellipse(16, 10, 13, 7, 7)
    cv.ellipse(11, 17, 2, 2, 6)
    cv.ellipse(21, 17, 2, 2, 6)
    return cv


def fighter_sff(palette, k):
    sprites = []
    for n, pose in enumerate(POSES):
        cv = fighter(pose, k)
        sprites.append((0, n, cv.w // 2, cv.h - 2, cv))
    p = portrait()
    sprites.append((9000, 0, 16, 32, p))
    sprites.append((9000, 1, 16, 32, p))
    return sff_bytes(sprites, palette)

# props: barrel, apple, bat

PROP_PAL = make_palette([(0, 0, 0), (150, 95, 45), (100, 60, 25), (190, 190, 190), (220, 40, 40), (50, 160, 60), (240, 230, 200), (70, 40, 15)])


def barrel(broken=False):
    cv = Canvas(40, 44)
    if broken:
        cv.rect(2, 34, 38, 42, 1)
        cv.rect(2, 38, 38, 42, 2)
        cv.rect(6, 30, 14, 36, 1)
        cv.rect(26, 31, 34, 37, 2)
        return cv
    cv.ellipse(20, 22, 18, 21, 1)
    cv.rect(2, 8, 38, 12, 3)
    cv.rect(2, 30, 38, 34, 3)
    cv.rect(10, 3, 12, 41, 2)
    cv.rect(28, 3, 30, 41, 2)
    return cv


def apple():
    cv = Canvas(20, 20)
    cv.ellipse(10, 12, 8, 7.5, 4)
    cv.rect(9, 2, 11, 6, 7)
    cv.ellipse(14, 4, 4, 2, 5)
    cv.ellipse(7, 9, 2, 2, 6)
    return cv


def bat_art():
    cv = Canvas(40, 16)
    for i in range(34):
        t = i / 34.0
        cv.rect(3 + i, 11 - 6 * t, 5 + i, 14 - 6 * t, 1)
    cv.ellipse(36, 5, 3, 3, 2)
    cv.rect(2, 9, 8, 13, 7)
    return cv


def prop_sff(pictures, extra=()):
    sprites = [(0, 0, p.w // 2, p.h - 1, p) for p in pictures[:1]]
    for n, p in enumerate(pictures[1:], 1):
        sprites.append((0, n, p.w // 2, p.h - 1, p))
    sprites.append((9000, 0, 16, 32, portrait()))
    sprites.append((9000, 1, 16, 32, portrait()))
    return sff_bytes(sprites, PROP_PAL)

# stage

STAGE_PAL = make_palette([(0, 0, 0), (60, 60, 92), (84, 84, 124), (40, 40, 64), (120, 100, 60), (90, 76, 46), (30, 30, 46), (170, 150, 90), (230, 210, 120), (150, 150, 170)])


def wall():
    cv = Canvas(64, 160)
    cv.rect(0, 0, 64, 160, 1)
    for y in range(0, 160, 16):                 # brick courses
        cv.rect(0, y, 64, y + 1, 3)
        off = 0 if (y // 16) % 2 == 0 else 16
        for x in range(off, 64, 32):
            cv.rect(x, y, x + 1, y + 16, 3)
    cv.rect(0, 0, 64, 140, 1)
    for y in range(0, 140, 14):
        cv.rect(0, y, 64, y + 1, 3)
        off = 0 if (y // 14) % 2 == 0 else 16
        for x in range(off, 64, 32):
            cv.rect(x, y, x + 1, y + 14, 3)
    cv.rect(10, 40, 54, 100, 6)                  # a window
    cv.rect(14, 44, 50, 96, 2)
    cv.rect(31, 44, 33, 96, 6)
    cv.rect(14, 68, 50, 70, 6)
    cv.rect(0, 140, 64, 160, 9)                  # a curb at the foot of the wall
    cv.rect(0, 140, 64, 143, 2)
    return cv


def floor():
    cv = Canvas(64, 80)
    cv.rect(0, 0, 64, 80, 4)
    for y in range(0, 80, 20):
        cv.rect(0, y, 64, y + 1, 5)
    for x in range(0, 64, 32):
        cv.rect(x, 0, x + 1, 80, 5)
    cv.rect(0, 0, 64, 2, 6)
    cv.rect(24, 34, 40, 38, 7)                   # a lane marking
    return cv


def stage_sff():
    w, f = wall(), floor()
    return sff_bytes([(0, 0, 0, 160, w), (0, 1, 0, 0, f)], STAGE_PAL)

# cinematic: a plain title card drawn with a tiny built-in font

GLYPHS = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"], "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"], "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "G": ["01111", "10000", "10000", "10011", "10001", "10001", "01111"], "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"], "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"], "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"], "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"], "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"], "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"], " ": ["00000"] * 7,
}


def text(cv, s, x, y, scale, c):
    for ch in s:
        g = GLYPHS[ch]
        for r, row in enumerate(g):
            for q, bit in enumerate(row):
                if bit == "1":
                    cv.rect(x + q * scale, y + r * scale, x + (q + 1) * scale, y + (r + 1) * scale, c)
        x += 6 * scale


TITLE_PAL = make_palette([(0, 0, 0), (20, 22, 48), (240, 200, 40), (230, 90, 60), (250, 250, 250), (60, 70, 130)])


def title_card():
    cv = Canvas(320, 240)
    cv.rect(0, 0, 320, 240, 1)
    cv.rect(0, 150, 320, 240, 5)
    cv.rect(0, 150, 320, 154, 3)
    text(cv, "BEAT EM UP", 40, 70, 5, 2)
    text(cv, "SAMPLE PACK", 76, 124, 3, 4)
    return cv

# ---------------------------------------------------------------------------------------------------------------- text files

ANIM_NUMBERS = [0, 5, 6, 10, 11, 12, 20, 21, 40, 41, 42, 43, 44, 45, 46, 47, 100, 105, 120, 121, 122, 130, 131, 132, 140, 141, 142,
                150, 151, 152, 170, 181, 190, 191, 192, 195,
                5000, 5001, 5002, 5005, 5006, 5007, 5010, 5011, 5012, 5015, 5016, 5017, 5020, 5021, 5022, 5025, 5026, 5027, 5030,
                5035, 5040, 5050, 5051, 5061, 5070, 5080, 5090, 5100, 5101, 5110, 5120, 5150, 5160, 5170, 5200, 5210, 5300]


def sprite_for(anim):
    """Which picture a stock animation shows."""
    if anim in (20, 21, 100, 105, 40, 41, 42, 43, 44, 45, 46, 47):
        return 1
    if anim in (170, 5030, 5035, 5040, 5050, 5051, 5061, 5070, 5080, 5090, 5100, 5101, 5110, 5120, 5150, 5160, 5300):
        return 5
    if 5000 <= anim < 5030 or anim in (5170, 5200, 5210):
        return 4
    return 0


def box(k, x0, y0, x1, y1):
    return "%d, %d, %d, %d" % (round(x0 * k), round(-y1 * k), round(x1 * k), round(-y0 * k))


def air_text(k, extra=""):
    out = ["; Animations. Group 0 holds the pictures: 0 idle, 1 and 2 walking, 3 punch, 4 hurt, 5 lying, 6 kick, 7 grab.",
           "; Every stock animation has a finite length: the engine's common states wait for AnimTime = 0.", ""]
    body = "Clsn2Default: 1\n Clsn2[0] = %s\n" % box(k, -9, 0, 9, 58)
    lying = "Clsn2Default: 1\n Clsn2[0] = %s\n" % box(k, -30, 0, 20, 14)
    for a in ANIM_NUMBERS:
        pic = sprite_for(a)
        out.append("[Begin Action %d]" % a)
        out.append(lying if pic == 5 else body)
        if a == 0:
            out.append("0,0, 0,0, -1")
        elif a == 20:
            out.append("0,1, 0,0, 8\n0,2, 0,0, 8")
        elif a == 21:
            out.append("0,2, 0,0, 8\n0,1, 0,0, 8")
        else:
            out.append("0,%d, 0,0, 6\n0,%d, 0,0, 6" % (pic, pic))
        out.append("")
    out.append(extra)
    return "\n".join(out)


def hero_air(k):
    extra = []
    # 200: punch. The attack box is on the middle frame only. 210: kick, slower and stronger.
    extra.append("[Begin Action 200]\nClsn2Default: 1\n Clsn2[0] = %s\n0,3, 0,0, 3\nClsn1: 1\n Clsn1[0] = %s\n0,3, 0,0, 3\n0,0, 0,0, 6\n" %
                 (box(k, -9, 0, 9, 58), box(k, 8, 32, 36, 42)))
    extra.append("[Begin Action 210]\nClsn2Default: 1\n Clsn2[0] = %s\n0,6, 0,0, 6\nClsn1: 1\n Clsn1[0] = %s\n0,6, 0,0, 5\n0,0, 0,0, 10\n" %
                 (box(k, -9, 0, 9, 58), box(k, 10, 12, 38, 26)))
    return air_text(k, "\n".join(extra))


def enemy_air(k, grab):
    extra = ["[Begin Action 200]\nClsn2Default: 1\n Clsn2[0] = %s\n0,3, 0,0, %d\nClsn1: 1\n Clsn1[0] = %s\n0,3, 0,0, 3\n0,0, 0,0, 10\n" %
             (box(k, -9, 0, 9, 58), 6 if k == 1 else 9, box(k, 8, 32, 36, 42))]
    if grab:
        extra.append("[Begin Action 800]\nClsn2Default: 1\n Clsn2[0] = %s\n0,7, 0,0, 6\nClsn1: 1\n Clsn1[0] = %s\n0,7, 0,0, 4\n0,0, 0,0, 8\n" %
                     (box(k, -9, 0, 9, 58), box(k, 8, 28, 30, 46)))
        extra.append("[Begin Action 801]\nClsn2Default: 1\n Clsn2[0] = %s\n0,7, 0,0, 8\n0,7, 0,0, 8\n0,7, 0,0, 8\n0,7, 0,0, 8\n0,7, 0,0, 8\n0,0, 0,0, 12\n" %
                     box(k, -9, 0, 9, 58))
    return air_text(k, "\n".join(extra))


def cns_constants(life, attack, defence, k, walk, extra_info=""):
    return """; Constants. Same keys as any MUGEN character; only the numbers matter here.
[Data]
life = %d
attack = %d
defence = %d
fall.defence_up = 50
liedown.time = 50
airjuggle = 15
sparkno = 2
guard.sparkno = 40
KO.echo = 0
volume = 0
IntPersistIndex = 60
FloatPersistIndex = 40

[Size]
xscale = 1
yscale = 1
ground.back = %d
ground.front = %d
air.back = 12
air.front = 12
height = %d
attack.dist = 160
proj.attack.dist = 90
proj.doscale = 0
head.pos = -5, %d
mid.pos = -5, %d
shadowoffset = 0
draw.offset = 0, 0
; Beat 'em up: how deep (z) this fighter's attacks reach: in front of it (toward the camera) and behind it.
attack.z.width = 10, 10

[Velocity]
walk.fwd = %.1f
walk.back = -%.1f
; Beat 'em up: walking speed in depth (magnitudes), up the screen and down the screen.
walk.up = %.1f
walk.down = %.1f
run.fwd = 4.6, 0
run.back = -4.5, -3.8
jump.neu = 0, -8.4
jump.back = -2.55
jump.fwd = 2.5
runjump.back = -2.55, -8.1
runjump.fwd = 4, -8.1
airjump.neu = 0, -8.1
airjump.back = -2.55
airjump.fwd = 2.5
air.gethit.groundrecover = -.15, -3.5
air.gethit.airrecover.mul = .5, .2
air.gethit.airrecover.add = 0, -4.5
air.gethit.airrecover.back = -1
air.gethit.airrecover.fwd = 0
air.gethit.airrecover.up = -2
air.gethit.airrecover.down = 1.5

[Movement]
airjump.num = 0
airjump.height = 35
yaccel = .44
stand.friction = .85
crouch.friction = .82
stand.friction.threshold = 2
crouch.friction.threshold = .05
air.gethit.groundlevel = 25
air.gethit.groundrecover.ground.threshold = -20
air.gethit.groundrecover.groundlevel = 10
air.gethit.airrecover.threshold = -1
air.gethit.airrecover.yaccel = .35
air.gethit.trip.groundlevel = 15
down.bounce.offset = 0, 20
down.bounce.yaccel = .4
down.bounce.groundlevel = 12
down.friction.threshold = .05
""" % (life, attack, defence, round(15 * k), round(16 * k), round(60 * k), round(-90 * k), round(-60 * k), walk, walk * 0.9, walk * 0.7, walk * 0.7)


ROUND_STATES = """
; Round states the engine enters at the end of a round: lose (170), win (180, 181).
[Statedef 170]
type = S
ctrl = 0
anim = 170
velset = 0, 0

[State 170, 1]
type = NotHitBy
trigger1 = 1
value = SCA
time = 1

[Statedef 180]
type = S

[State 180, 1]
type = ChangeState
trigger1 = Time = 0
value = 181

[Statedef 181]
type = S
ctrl = 0
anim = 181
velset = 0, 0

[State 181, 1]
type = NotHitBy
trigger1 = 1
value = SCA
time = 1
"""


def hitdef(damage, fall=0, sparkno=0, velocity="-3", air="-2, -3", pause="8, 8", hittime=12, slide=12, attr="S, NA", extra=""):
    return """[State %%d, hit]
type = HitDef
trigger1 = Time = 0
attr = %s
damage = %s, 0
animtype = Light
hitflag = MAF
guardflag = MA
pausetime = %s
sparkno = %d
sparkxy = -10, -60
hitsound = 5, 0
guardsound = 6, 0
ground.type = High
ground.slidetime = %d
ground.hittime = %d
ground.velocity = %s
air.velocity = %s
fall = %d
%s""" % (attr, damage, pause, sparkno, slide, hittime, velocity, air, fall, extra)


def attack_state(no, anim, damage, fall=0, velocity="-3", air="-2, -3", hittime=12, sound=None):
    hd = hitdef(damage, fall=fall, velocity=velocity, air=air, hittime=hittime) % no
    snd = "\n[State %d, swing]\ntype = PlaySnd\ntrigger1 = Time = 0\nvalue = 0, 0\n" % no if sound else ""
    return """[Statedef %d]
type = S
movetype = A
physics = S
juggle = 1
ctrl = 0
anim = %d
velset = 0, 0
sprpriority = 2

%s%s
[State %d, end]
type = ChangeState
trigger1 = AnimTime = 0
value = 0
ctrl = 1
""" % (no, anim, hd, snd, no)


WALK_CONTROLLER = """; Beat 'em up walk (state 6900 lives in the game's beu_common.cns): any direction key walks, including up and down.
[State -1, walk]
type = ChangeState
value = 6900
triggerall = command = "holdfwd" || command = "holdback" || command = "holdup" || command = "holddown"
trigger1 = statetype = S && ctrl && stateno != 6900
"""

CMD_HEAD = """; Commands. The four hold commands are what the beat 'em up walk needs, and common1.cns needs recovery. Buttons: a punch, x kick, b jump, y throw weapon, z drop weapon.
[Remap]
x = x
y = y
z = z
a = a
b = b
c = c
s = s

[Defaults]
command.time = 15
command.buffer.time = 1

[Command]
name = "holdfwd"
command = /$F
time = 1

[Command]
name = "holdback"
command = /$B
time = 1

[Command]
name = "holdup"
command = /$U
time = 1

[Command]
name = "holddown"
command = /$D
time = 1

; The game's common states (common1.cns) read this one in state 5050, so every character that loads them must define it.
[Command]
name = "recovery"
command = x+y
time = 1
"""


def command(name, buttons):
    return '\n[Command]\nname = "%s"\ncommand = %s\ntime = 1\n' % (name, buttons)


def hero_files():
    cmd = CMD_HEAD + command("atk", "a") + command("kick", "x") + command("jump", "b") + command("throw", "y") + command("drop", "z")
    cmd += """
[Statedef -1]

[State -1, punch]
type = ChangeState
value = 200
triggerall = command = "atk"
trigger1 = statetype = S && ctrl

[State -1, kick]
type = ChangeState
value = 210
triggerall = command = "kick"
trigger1 = statetype = S && ctrl

[State -1, jump]
type = ChangeState
value = 40
triggerall = command = "jump"
trigger1 = statetype = S && ctrl

[State -1, throw weapon]
type = ChangeState
value = 700
triggerall = command = "throw" && WeaponID != 0
trigger1 = statetype = S && ctrl

[State -1, drop weapon]
type = ChangeState
value = 710
triggerall = command = "drop" && WeaponID != 0
trigger1 = statetype = S && ctrl

""" + WALK_CONTROLLER
    states = cns_constants(1000, 100, 100, 1.0, 2.0) + "\n"
    # The punch hits harder with a melee weapon: WeaponType is 1 for melee (the bat), 0 with nothing in hand.
    states += attack_state(200, 200, "ifelse(WeaponType = 1, 34, 14)", sound=True) + "\n"
    states += attack_state(210, 210, "ifelse(WeaponType = 1, 48, 24)", fall=1, velocity="-4", air="-3, -5", hittime=20, sound=True) + "\n"
    states += """[Statedef 700]
type = S
movetype = A
physics = S
ctrl = 0
anim = 200
velset = 0, 0

[State 700, throw]
type = WeaponThrow
trigger1 = Time = 2

[State 700, end]
type = ChangeState
trigger1 = AnimTime = 0
value = 0
ctrl = 1

[Statedef 710]
type = S
movetype = I
physics = S
ctrl = 0
anim = 0
velset = 0, 0

[State 710, drop]
type = WeaponDrop
trigger1 = Time = 2

[State 710, end]
type = ChangeState
trigger1 = Time = 8
value = 0
ctrl = 1
""" + ROUND_STATES
    return {"cmd": cmd, "cns": states, "air": hero_air(1.0)}


def enemy_files(kind, boss):
    k = 1.4 if boss else 1.0
    cmd = CMD_HEAD + command("atk", "a")
    if boss:
        cmd += command("grab", "b")
    cmd += "\n[Statedef -1]\n\n"
    if boss:
        cmd += """[State -1, grab]
type = ChangeState
value = 800
triggerall = command = "grab"
trigger1 = statetype = S && ctrl

"""
    cmd += """[State -1, punch]
type = ChangeState
value = 200
triggerall = command = "atk"
trigger1 = statetype = S && ctrl

""" + WALK_CONTROLLER
    states = cns_constants(1200 if boss else 150, 110 if boss else 100, 100, k, 1.6 if boss else 1.5) + "\n"
    states += attack_state(200, 200, 40 if boss else 12, fall=1 if boss else 0, velocity="-4", air="-3, -4") + "\n"
    if boss:
        # A grab is a normal throw: a HitDef with a throw attribute puts the victim in state 6950 (beu_common.cns), then the grabber
        # holds it in front (TargetBind), hurts it, and throws it with TargetState 6951 and a velocity that may have a z part.
        states += """[Statedef 800]
type = S
movetype = A
physics = S
ctrl = 0
anim = 800
velset = 0, 0
sprpriority = 2

[State 800, grab]
type = HitDef
trigger1 = Time = 0
attr = S, NT
hitflag = M
p2stateno = 6950
p2getp1state = 0
p1stateno = 801
guard.dist = 0
pausetime = 0, 0

[State 800, end]
type = ChangeState
trigger1 = AnimTime = 0
value = 0
ctrl = 1

[Statedef 801]
type = S
movetype = A
physics = S
ctrl = 0
anim = 801
velset = 0, 0

[State 801, hold]
type = TargetBind
trigger1 = 1
pos = 30, 0

[State 801, hurt]
type = TargetLifeAdd
trigger1 = AnimElem = 3
value = -60

[State 801, throw]
type = TargetState
trigger1 = AnimElem = 5
value = 6951

[State 801, throw velocity]
type = TargetVelSet
trigger1 = AnimElem = 5
x = 7
y = -6
z = 0

[State 801, end]
type = ChangeState
trigger1 = AnimTime = 0
value = 0
ctrl = 1

"""
    states += ROUND_STATES
    return {"cmd": cmd, "cns": states, "air": enemy_air(k, boss)}


def prop_cns(life):
    return cns_constants(life, 100, 100, 1.0, 0) + "\n; A prop needs no states of its own beyond the round ones: the stock ones (stand 0, hit 5000...) come from common1.cns.\n" + ROUND_STATES


EMPTY_CMD = CMD_HEAD + """
[Statedef -1]

[State -1, nothing]
type = Null
trigger1 = 0
"""


def char_def(name, display, files, extra=""):
    return """[Info]
name = "%s"
displayname = "%s"
versiondate = 12,29,2026
mugenversion = 1.1
author = "MugenA sample pack"
pal.defaults = 1
localcoord = 320, 240

[Files]
cmd = %s.cmd
cns = %s.cns
st = %s.cns
stcommon = common1.cns
sprite = %s.sff
anim = %s.air
sound = %s.snd
%s""" % (name, display, files, files, files, files, files, files, extra)


def beatemup(**kv):
    return "\n[BeatEmUp]\n" + "".join("%s = %s\n" % (k.replace("_", "."), v) for k, v in kv.items())

# ---------------------------------------------------------------------------------------------------------------- pack content

PACK_DEF = """; The sample pack of the beat 'em up mode. Everything in it is generated by tools/beu/make_sample_pack.py.
[Info]
name = "Sample Pack"
author = "MugenA"
version = 1.0
mugenversion = 1.1
beuversion = 1

[Players]
; one hero: players/hero/hero.def
hero

[Levels]
1 = levels/1/level.def
2 = levels/2/level.def
cinematic.intro = cinematics/intro.def

[Rules]
lives = 3
continues = 2
friendlyfire = 0
dropin = 1
maxenemies = 6
life.mul = 100
"""

STAGE_DEF = """; Street stage: a walkable floor (z from -30 to 30) in front of a brick wall. Units are 320 x 240.
[Info]
name = "Back Alley"
displayname = "Back Alley"
versiondate = 12,29,2026
mugenversion = 1.1
author = "MugenA sample pack"

[Camera]
startx = 0
starty = 0
; The level is 640 units wide (0 to 640): the camera's centre travels from 160 to 480.
boundleft = 160
boundright = 480
boundhigh = 0
boundlow = 0
verticalfollow = 0
floortension = 0
tension = 60
overdrawhigh = 0
overdrawlow = 0
cuthigh = 0
cutlow = 0

[PlayerInfo]
p1startx = 40
p1starty = 0
p1facing = 1
p2startx = 600
p2starty = 0
p2facing = -1
p3startx = 40
p3starty = 0
p3facing = 1
p4startx = 600
p4starty = 0
p4facing = -1
leftbound = -20
rightbound = 660
; Beat 'em up: where the heroes start in depth.
p1startz = 10
p2startz = 10
p3startz = 0
p4startz = 20

[Bound]
screenleft = 10
screenright = 10

[StageInfo]
zoffset = 190
autoturn = 1
resetBG = 1
localcoord = 320, 240
xscale = 1
yscale = 1

[Shadow]
intensity = 96
color = 0, 0, 0
yscale = .3
fade.range = 0, 0

[Reflection]
intensity = 0

[Music]
bgmusic =
bgmvolume = 100

; Beat 'em up: the floor is a band of depth. zmin is the back edge (up the screen), zmax the front edge. One screen unit of z
; moves a character zscale pixels down the screen.
[BeatEmUp]
zmin = -30
zmax = 30
zscale = 1
bodydepth = 10

[BGdef]
spr = street.sff
debugbg = 0

[BG wall]
type = normal
spriteno = 0, 0
layerno = 0
start = 0, -30
delta = 1, 1
tile = 1, 0
mask = 0

[BG floor]
type = normal
spriteno = 0, 1
layerno = 0
start = 0, -30
delta = 1, 1
tile = 1, 0
mask = 0
"""

APPLE_ITEM = """; An item: what is on the floor (prop), how it is taken, and what it does.
[Item]
name = "Apple"
prop = props/apple/apple.def
pickup = walk
pickup.range = 20, 12
lifetime = 900

[Effect]
life = +30
score = 50
"""

BAT_ITEM = """; A weapon: held by the hero, it makes the hero's attacks stronger (the hero's own files decide how, with WeaponType).
[Item]
name = "Bat"
prop = props/bat/bat.def
pickup = walk
pickup.range = 22, 12

[Weapon]
type = melee
id = 7
durability = 8
"""

LEVEL_1 = """; Level 1. Units are the stage's: x = 0 is the left end of the street and the level is 640 long.
[Level]
name = "Back Alley"
stage = stages/street.def
intro = cinematics/intro.def
start.pos = 40, 0, 10
scrollback = 0
; bgm = music/street.ogg        ; not played yet: the music rule is read and logged only

[Section 1]
; Free walking. The camera follows; the section ends when the hero reaches x = 330.
bound = 0, 640
clear = HeroXMax >= 330

[Section 2]
; First fight: the camera locks where it is and no one leaves until every enemy is down and no wave is left.
lock = 1
bound = 0, 640

[Section 3]
bound = 0, 640
clear = HeroXMax >= 590

[Section 4]
; The last fight. next = 0 ends the level when it is cleared.
lock = 1
bound = 0, 640
next = 0

[Prop 1]
def = props/barrel/barrel.def
pos = 170, 0, 15
drop = apple, 100

[Prop 2]
def = props/barrel/barrel.def
pos = 470, 0, -10
drop = bat, 100

[Item 1]
item = apple
pos = 260, 0, 20

[Event hint]
when = Section = 1 && SectionTime = 20
do = message, 150, Walk right and break the barrel

[Event fight]
when = Section = 2 && SectionTime = 10
do = message, 120, Fight!

[Wave 2.1]
spawn = thug, 2, 0
delay = 40
from = right

[Wave 2.2]
when = Section = 2 && NumEnemy <= 1 && SectionTime > 80
spawn = thug, 2, 0
delay = 40
from = left
drop = apple, 50

[Wave 4.1]
spawn = thug, 3, 0
delay = 30
from = right

[Wave 4.2]
when = Section = 4 && NumEnemy = 0 && SectionTime > 60
spawn = thug, 2, 0
delay = 30
from = left
drop = bat, 100
"""

LEVEL_2 = """; Level 2: a short walk and a boss.
[Level]
name = "Warehouse"
stage = stages/street.def
start.pos = 40, 0, 0
scrollback = 0

[Section 1]
bound = 0, 640
clear = HeroXMax >= 300

[Section 2]
lock = 1
bound = 0, 640
next = 0

[Item 1]
item = apple
pos = 220, 0, 10

[Event boss]
when = Section = 2 && NumEnemy(bruiser) > 0 && SectionTime = 60
do = message, 120, Boss: the Bruiser

[Wave 2.1]
spawn = thug, 3, 0
delay = 30
from = right

[Wave 2.2]
when = Section = 2 && NumEnemy = 0 && SectionTime > 40
spawn = bruiser, 1, 0
from = right
"""

INTRO_DEF = """; A cinematic is a MUGEN storyboard: scenes made of animated layers. (The game does not play cinematics yet; this file is
; checked and kept for when it does.)
[SceneDef]
spr = intro.sff
startscene = 0

[Begin Action 0]
0,0, 0,0, -1

[Scene 0]
fadein.time = 10
fadein.col = 0, 0, 0
fadeout.time = 10
fadeout.col = 0, 0, 0
clearcolor = 0, 0, 0
layerall.pos = 0, 0
layer0.anim = 0
layer0.offset = 0, 0
end.time = 150
"""

README = """The sample pack of the MugenA beat 'em up mode.

Every file here was written by tools/beu/make_sample_pack.py: the pictures are rectangles and ellipses, the sounds are
synthesized tones, and nothing comes from another game or character. Copy this folder, rename it, and change what you like.
Run the validator before playing:  beu_validate <game folder> beatemup/sample
The guide to every file is docs/beatemup/GUIDE.md.

  pack.def              the pack: name, heroes, levels, rules
  players/hero/         the hero (a normal MUGEN character plus the walk and the weapon states)
  enemies/thug/         an enemy; enemies/bruiser/ a boss that also grabs
  props/                what lies on the floor: a barrel you can break, and the pictures of the two items
  items/                an apple (heals) and a bat (a weapon)
  stages/street.*       the stage: a floor with depth in front of a wall
  levels/1, levels/2    the levels: sections, waves, props, items and events
  cinematics/           a title card
"""

# ---------------------------------------------------------------------------------------------------------------- writing

def write(root, rel, data):
    path = os.path.join(root, "beatemup", PACK, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    mode = "wb" if isinstance(data, bytes) else "w"
    with open(path, mode, **({} if mode == "wb" else {"newline": "\n", "encoding": "utf-8"})) as f:
        f.write(data)


def character(root, folder, name, display, palette, k, files, beu=None, prop_pictures=None):
    base = "%s/%s" % (folder, name)
    write(root, base + "/%s.def" % name, char_def(name, display, name) + (beatemup(**beu) if beu else ""))
    write(root, base + "/%s.cmd" % name, files["cmd"])
    write(root, base + "/%s.cns" % name, files["cns"])
    write(root, base + "/%s.air" % name, files["air"])
    write(root, base + "/%s.sff" % name, prop_sff(prop_pictures) if prop_pictures else fighter_sff(palette, k))
    write(root, base + "/%s.snd" % name, snd_bytes(SOUNDS))


def prop_air(pictures):
    out = ["; A prop's pictures: 0 as it stands, 1 broken. Every stock animation shows one of them and is finite."]
    box_ = "Clsn2Default: 1\n Clsn2[0] = -14, -34, 14, 0\n"
    for a in ANIM_NUMBERS:
        pic = 1 if (len(pictures) > 1 and a in (5150, 5100, 5101, 5110, 5120, 5030, 5035, 5040, 5050, 5051, 5061, 5070, 5080, 5090, 5160, 170)) else 0
        out.append("[Begin Action %d]\n%s" % (a, box_ if len(pictures) > 1 else ""))
        out.append("0,0, 0,0, -1" if a == 0 else "0,%d, 0,0, 6\n0,%d, 0,0, 6" % (pic, pic))
        out.append("")
    return "\n".join(out)


def copy_common1(root, source):
    """Puts a copy of the game's common1.cns next to every character (the engine looks next to the character first, so the pack then
    works in a game folder that has no data/common1.cns). The file is MUGEN's own and is never stored in the repository."""
    with open(source, "rb") as f:
        data = f.read()
    pack = os.path.join(root, "beatemup", PACK)
    for folder, _, files in os.walk(pack):
        if any(name.endswith(".def") and name != "pack.def" for name in files) and any(name.endswith(".cns") for name in files):
            with open(os.path.join(folder, "common1.cns"), "wb") as out:
                out.write(data)


def main(root, common1=None):
    write(root, "pack.def", PACK_DEF)
    write(root, "README.txt", README)
    hero = hero_files()
    character(root, "players", "hero", "Hero", HERO, 1.0, hero)
    thug = enemy_files("thug", False)
    character(root, "enemies", "thug", "Thug", THUG, 1.0, thug,
              beu=dict(type="enemy", name='"Thug"', score=100, aggression=55, attack_range="28, 10", drop="apple, 15", attack="a"))
    boss = enemy_files("bruiser", True)
    character(root, "enemies", "bruiser", "Bruiser", BOSS, 1.4, boss,
              beu=dict(type="boss", name='"Bruiser"', score=1000, aggression=70, attack_range="40, 14", token=0, lifebar="boss", attack="a",
                       grab="b, 30"))
    # props: the barrel (breakable, team 2) and the pictures of the two items
    bpics = [barrel(), barrel(True)]
    barrel_files = {"cmd": EMPTY_CMD, "cns": prop_cns(70), "air": prop_air(bpics)}
    character(root, "props", "barrel", "Barrel", None, 1.0, barrel_files, beu=dict(type="prop", name='"Barrel"', score=25, token=0),
              prop_pictures=bpics)
    for nm, pic in (("apple", apple()), ("bat", bat_art())):
        files = {"cmd": EMPTY_CMD, "cns": prop_cns(1000), "air": prop_air([pic])}
        character(root, "props", nm, nm.capitalize(), None, 1.0, files, beu=dict(type="prop", token=0), prop_pictures=[pic])
        # The folder of an item's prop is props/<name>/<name>.def, which is what the .item files point to.
    write(root, "items/apple.item", APPLE_ITEM)
    write(root, "items/bat.item", BAT_ITEM)
    write(root, "stages/street.def", STAGE_DEF)
    write(root, "stages/street.sff", stage_sff())
    write(root, "levels/1/level.def", LEVEL_1)
    write(root, "levels/2/level.def", LEVEL_2)
    write(root, "cinematics/intro.def", INTRO_DEF)
    write(root, "cinematics/intro.sff", sff_bytes([(0, 0, 0, 0, title_card())], TITLE_PAL))


if __name__ == "__main__":
    args = sys.argv[1:]
    common1 = None
    if len(args) == 3 and args[1] == "--common1":
        common1 = args[2]
        args = args[:1]
    if len(args) != 1:
        sys.exit("usage: make_sample_pack.py <game folder> [--common1 <path to common1.cns>]")
    main(args[0], common1)
    if common1:
        copy_common1(args[0], common1)
    print("sample pack written to %s" % os.path.join(sys.argv[1], "beatemup", PACK))
