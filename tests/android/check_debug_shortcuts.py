#!/usr/bin/env python3
"""P17 (D-095): the touch / pause-menu debug shortcuts must be exactly the engine's own.

Reads the console's default key bindings (con_keys in src/console.c) and the catalog of
android/.../DebugShortcuts.kt, and checks that every console binding has a catalog item with the same command, key and
modifiers, that the ids are unique, that nothing in the catalog invents a console command, and that the non-console
shortcuts (Game_DebugKeys: Ctrl+V/S/F/D, Pause, Scroll Lock, F12) are there. Exit code 0 = ok.
"""
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else "."
c = open(root + "/src/console.c", encoding="utf-8", errors="replace").read()
k = open(root + "/android/app/src/main/java/io/github/thalyson42/mugen/DebugShortcuts.kt", encoding="utf-8").read()

# engine: { mod, key, "command" }
tbl = c[c.index("static const ConKey con_keys[]"):]
tbl = tbl[:tbl.index("};")]
engine = {}
for m in re.finditer(r"\{\s*(0x[0-9A-Fa-f]+|\d+),\s*('(?:\\.|[^'])'|SDLK_[A-Z0-9_]+),\s*\"([^\"]+)\"\s*\}", tbl):
    mod = int(m.group(1), 0)
    key = m.group(2)
    engine[m.group(3)] = (mod, key)
assert len(engine) == 24, "expected 24 console bindings, found %d" % len(engine)

def mods_of(mod):
    out = set()
    if mod & 0xC0: out.add("CTRL")
    if mod & 0x300: out.add("ALT")
    if mod & 0x03: out.add("SHIFT")
    return out

def keycode_of(key):
    if key.startswith("SDLK_"):
        return "KEYCODE_" + key[5:]
    ch = key[1:-1]
    if ch == " ": return "KEYCODE_SPACE"
    if ch == "`": return "KEYCODE_GRAVE"
    return "KEYCODE_" + ch.upper()

items = []
for m in re.finditer(r'mk\((\d+),\s*G_\w+,\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)",\s*(NONE|intArrayOf\(([^)]*)\)),\s*KeyEvent\.(KEYCODE_\w+),\s*(true|false),\s*"([^"]*)"\)', k):
    mods = set() if m.group(5) == "NONE" else {x.strip() for x in m.group(6).split(",")}
    items.append(dict(id=int(m.group(1)), label=m.group(2), short=m.group(3), shortcut=m.group(4), mods=mods,
                      key=m.group(7), dbg=m.group(8) == "true", cmd=m.group(9)))
ids = [i["id"] for i in items]
errors = []
if len(ids) != len(set(ids)):
    errors.append("duplicate ids")
shorts = [i["short"] for i in items]
if len(shorts) != len(set(shorts)):
    errors.append("duplicate short labels")
by_cmd = {i["cmd"]: i for i in items}
if "consoletoggle" in by_cmd or 30 in ids:
    errors.append("console must not be assignable")
engine.pop("consoletoggle")
for cmd, (mod, key) in engine.items():
    it = by_cmd.get(cmd)
    if it is None:
        errors.append("console binding without a catalog item: " + cmd)
        continue
    if it["key"] != keycode_of(key):
        errors.append("%s: key %s != engine %s" % (cmd, it["key"], keycode_of(key)))
    if it["mods"] != mods_of(mod):
        errors.append("%s: mods %s != engine %s" % (cmd, sorted(it["mods"]), sorted(mods_of(mod))))
for it in items:
    if not it["cmd"].startswith("(") and it["cmd"] not in engine:
        errors.append("catalog command not in the engine's bindings: " + it["cmd"])
# the keys handled by Game_DebugKeys / Game_ReadInput
need = {"(Game_DebugKeys)": ("KEYCODE_D", {"CTRL"}), "(speedup)": ("KEYCODE_S", {"CTRL"}),
        "(frame skip)": ("KEYCODE_F", {"CTRL"}), "(vretrace)": ("KEYCODE_V", {"CTRL"}),
        "(pause)": ("KEYCODE_BREAK", set()), "(frame step)": ("KEYCODE_SCROLL_LOCK", set()),
        "(screenshot)": ("KEYCODE_F12", set())}
for cmd, (key, mods) in need.items():
    it = by_cmd.get(cmd)
    if it is None or it["key"] != key or it["mods"] != mods:
        errors.append("missing / wrong built-in shortcut " + cmd)
# every key of the engine's own keys is read where we say it is
g = open(root + "/src/gameloop.c", encoding="utf-8", errors="replace").read()
for needle in ["key == 'v'", "key == 's'", "key == 'f'", "key == 'd'", "SDLK_PAUSE", "SDLK_SCROLLOCK", "SDLK_F12"]:
    if needle not in g:
        errors.append("gameloop.c no longer has " + needle)
print("%d catalog items, %d engine console bindings" % (len(items), len(engine)))
for e in errors:
    print("FAIL", e)
sys.exit(1 if errors else 0)
