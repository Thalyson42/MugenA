#!/usr/bin/env python3
"""Checks the files of a generated sample pack the way the engine's loaders read them (src/sff.c, src/sound.c, src/anim.c):

    python3 tools/beu/check_sample_pack.py <game folder>

 - SFF v1.01: signature, version, subfile chain, every PCX decoded by an independent decoder (Pillow), the palette on the first image;
 - SND: signature, subfile chain, every sound a valid PCM WAV;
 - AIR: every animation refers to sprites that exist in the character's own SFF, every action number the common states use exists, and
   every animation except stand (0) ends (a state that waits for AnimTime = 0 would otherwise wait forever);
 - DEF: every file a character definition names exists.
Exit status 0 when everything checks out.
"""
import io
import os
import re
import struct
import sys
import wave

try:
    from PIL import Image
except ImportError:
    Image = None

errors = []


def err(path, msg):
    errors.append("%s: %s" % (path, msg))


def check_sff(path):
    d = open(path, "rb").read()
    if d[:12] != b"ElecbyteSpr\0":
        return err(path, "bad signature")
    version, groups, count, first, subsize = struct.unpack_from("<IiiII", d, 12)
    if version != 0x01000100 or subsize != 32 or first != 512:
        return err(path, "unexpected header")
    sprites = {}
    off, seen_palette = first, False
    for i in range(count):
        nxt, size, ax, ay, group, number, link, same = struct.unpack_from("<IIhhhhHB", d, off)
        data = d[off + 32:off + 32 + size]
        if size > 0:
            if i == 0 and same:
                err(path, "the first image must carry the palette")
            if Image is not None:
                try:
                    im = Image.open(io.BytesIO(data))
                    im.load()
                    if im.mode != ("L" if same else "P") or data[0] != 10 or im.size[0] < 1:
                        err(path, "image %d is not an 8-bit PCX" % i)
                    if not same and data[-769] != 12:
                        err(path, "image %d has no palette marker" % i)
                except Exception as e:  # noqa
                    err(path, "image %d does not decode: %s" % (i, e))
        sprites[(group, number)] = (ax, ay)
        if i + 1 < count and nxt != off + 32 + size:
            err(path, "image %d: the next offset does not follow the data" % i)
        off += 32 + size
    if off != len(d):
        err(path, "trailing bytes")
    return sprites


def check_snd(path):
    d = open(path, "rb").read()
    if d[:12] != b"ElecbyteSnd\0":
        return err(path, "bad signature")
    count, first = struct.unpack_from("<ii", d, 16)
    off = first
    for i in range(count):
        nxt, size, group, number = struct.unpack_from("<iiii", d, off)
        try:
            w = wave.open(io.BytesIO(d[off + 16:off + 16 + size]))
            if w.getcomptype() != "NONE" or w.getnframes() < 1:
                err(path, "sound %d,%d is empty or not PCM" % (group, number))
        except Exception as e:  # noqa
            err(path, "sound %d,%d: %s" % (group, number, e))
        off += 16 + size
    if off != len(d):
        err(path, "trailing bytes")


def check_air(path, sprites, need_actions):
    text = open(path, encoding="utf-8").read()
    actions = {}
    cur = None
    for line in text.splitlines():
        line = line.split(";")[0].strip()
        m = re.match(r"\[Begin Action (\d+)\]", line, re.I)
        if m:
            cur = int(m.group(1))
            actions[cur] = []
        elif cur is not None and re.match(r"^-?\d+\s*,\s*-?\d+\s*,\s*-?\d+\s*,\s*-?\d+\s*,\s*-?\d+", line):
            f = [int(x) for x in line.split(",")[:5]]
            actions[cur].append(f)
            if (f[0], f[1]) not in sprites:
                err(path, "action %d uses sprite %d,%d, which the SFF does not have" % (cur, f[0], f[1]))
    for a in need_actions:
        if a not in actions:
            err(path, "action %d is missing" % a)
    for a, els in actions.items():
        if not els:
            err(path, "action %d has no frames" % a)
        elif a != 0 and any(e[4] < 0 for e in els):
            err(path, "action %d never ends (a state that waits for AnimTime = 0 would hang)" % a)
    return actions


def main(root):
    pack = os.path.join(root, "beatemup", "sample")
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import make_sample_pack as m
    n = 0
    for dirpath, _, files in os.walk(pack):
        for f in sorted(files):
            p = os.path.join(dirpath, f)
            if f.endswith(".sff"):
                check_sff(p); n += 1
            elif f.endswith(".snd"):
                check_snd(p); n += 1
    for folder in ("players/hero", "enemies/thug", "enemies/bruiser", "props/barrel", "props/apple", "props/bat"):
        name = folder.split("/")[1]
        base = os.path.join(pack, folder, name)
        sprites = check_sff(base + ".sff") or {}
        check_air(base + ".air", sprites, m.ANIM_NUMBERS)
        text = open(base + ".def", encoding="utf-8").read()
        for key in ("cmd", "cns", "st", "sprite", "anim", "sound"):
            mm = re.search(r"^%s\s*=\s*(\S+)" % key, text, re.M)
            if not mm:
                err(base + ".def", "no %s" % key)
            elif key != "stcommon" and not os.path.exists(os.path.join(pack, folder, mm.group(1))):
                err(base + ".def", "%s = %s does not exist" % (key, mm.group(1)))
        # every command the game's common1.cns reads must exist in the character's own .cmd
        cmd_text = open(os.path.join(pack, folder, name + ".cmd"), encoding="utf-8").read()
        for need in ("holdfwd", "holdback", "holdup", "holddown", "recovery"):
            if not re.search(r'^name\s*=\s*"%s"' % need, cmd_text, re.M | re.I):
                err(base + ".cmd", 'command "%s" is not defined (common1.cns reads it)' % need)
        for sp in ((0, 0), (9000, 0), (9000, 1)):
            if sp not in sprites:
                err(base + ".sff", "sprite %d,%d is missing" % sp)
        n += 1
    if errors:
        unique = sorted(set(errors))
        print("\n".join(unique))
        print("%d problem(s)" % len(unique))
        return 1
    print("sample pack ok: %d files checked%s" % (n, "" if Image else " (Pillow missing: PCX pictures were not decoded)"))
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_sample_pack.py <game folder>")
    sys.exit(main(sys.argv[1]))
