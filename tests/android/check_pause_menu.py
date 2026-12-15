#!/usr/bin/env python3
"""P18 (D-097): the in-engine pause menu (src/pausemenu.c) must only run commands the console really has, and cover the
engine's own debug bindings. Also checks that no Android view of the pause menu is left and that the hooks are in place.
Exit code 0 = ok.
"""
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else "."
rd = lambda p: open(os.path.join(root, p), encoding="utf-8", errors="replace").read()
pm, con, loop, flow, title = (rd("src/pausemenu.c"), rd("src/console.c"), rd("src/gameloop.c"),
                              rd("src/gameflow.c"), rd("src/title.c"))
fail = []

# commands of the debug window
cmds = re.findall(r'DBG_CMD,\s*"([^"]+)"', pm)
assert len(cmds) >= 20, "debug window commands not found: %d" % len(cmds)
registered = set(re.findall(r'CmdTable_Add\("([^"]+)"', con))
for c in cmds:
    if c.split()[0] not in registered:
        fail.append("debug window runs an unknown console command: " + c)

# every binding of the console, but the training toggle (the window lives inside training), is in the window
bind = con[con.index("static const ConKey con_keys[]"):]
bind = bind[:bind.index("};")]
bound = re.findall(r'"([^"]+)"\s*\}', bind)
assert len(bound) == 24, "expected 24 console bindings, found %d" % len(bound)
for b in bound:
    if b in ("toggletrainingmode", "consoletoggle"):
        continue
    if b not in cmds:
        fail.append("console binding missing in the debug window: " + b)
if "consoletoggle" in cmds:
    fail.append("debug menu must not open the console")
if "toggletrainingmode" in cmds:
    fail.append("the debug window must not toggle the training mode it lives in")

# the Ctrl+V/S/F/D actions of Game_DebugKeys are items too
for k in ("DBG_SPEED", "DBG_SKIP", "DBG_VSYNC", "DBG_INFO", "DBG_SHOT"):
    if "%s," % k not in pm:
        fail.append("missing item kind " + k)
for ch in "svfd":
    if "Game_DebugCtrl('%s')" % ch not in pm:
        fail.append("Game_DebugCtrl('%s') is not run by the window" % ch)

# pages fit the pane
for name, count in re.findall(r'\{\s*"([^"]+)",\s*dbg_\w+,\s*(\d+)\s*\}', pm):
    if int(count) > 8:
        fail.append("page too long: " + name)
for arr, count in re.findall(r"static const PmDebugItem (dbg_\w+)\[\] = \{(.*?)\n\};", pm, re.S):
    pass
for m in re.finditer(r"static const PmDebugItem (dbg_\w+)\[\] = \{(.*?)\n\};", pm, re.S):
    n = len(re.findall(r'\{\s*"', m.group(2)))
    decl = re.search(r'\{\s*"[^"]+",\s*%s,\s*(\d+)\s*\}' % m.group(1), pm)
    if not decl or int(decl.group(1)) != n:
        fail.append("page %s: declared count differs from its %d items" % (m.group(1), n))

# the three entries of the pause menu, the confirmation and the exits
for s in ('"Resume"', '"Character Select"', '"Main Menu"', '"Yes"', '"No"'):
    if s not in pm:
        fail.append("missing text " + s)
if "g_pmExitTarget == 2" not in flow or "intro_played = 1" not in flow:
    fail.append("Match_Run does not send 'Main Menu' to the title screen")
if "PauseMenu_Update(screen)" not in flow:
    fail.append("Match_Update does not call the pause menu")
if "PauseMenu_Draw()" not in loop or "PauseMenu_DrawTraining(" not in title:
    fail.append("missing in-engine pause menu")
if "ev.key.keysym.sym == SDLK_ESCAPE" not in rd("src/events.c"):
    fail.append("physical Escape must be ignored")
if "PauseMenu_OpenDebug()" not in title or '"Debug"' not in pm:
    fail.append("the training menu has no Debug row")

# nothing of the menu is an Android view any more
kt = os.path.join(root, "android/app/src/main/java/io/github/thalyson42/mugen")
if os.path.exists(os.path.join(kt, "PauseMenuView.kt")):
    fail.append("PauseMenuView.kt is back")
for f in os.listdir(kt):
    if f.endswith(".kt") and "PauseMenuView" in open(os.path.join(kt, f), encoding="utf-8").read().replace("PauseMenuView.kt", ""):
        # PauseControl.kt names it only in a comment
        if "class PauseMenuView" in open(os.path.join(kt, f), encoding="utf-8").read():
            fail.append("a PauseMenuView class in " + f)

if fail:
    print("\n".join(fail))
    sys.exit(1)
print("pause menu ok: %d commands, %d console bindings covered" % (len(cmds), len(bound) - 2))
