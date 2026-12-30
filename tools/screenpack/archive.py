"""Assemble an installable ZIP without copying saves, rosters or game data."""
import pathlib
import sys
import zipfile

root = pathlib.Path(__file__).resolve().parents[2]
files = ['LEIA-ME.txt', 'system.def', 'system-64.def', 'system-classic.def',
         'fight.def', 'glass.def', 'glass.sff', 'glass-online.def', 'glass-online.sff', 'system.sff', 'system.snd',
         'hud-v2.def', 'hud-v2.sff', 'panes.def', 'interface.sff', 'online-ui.sff']
if len(sys.argv) != 2:
    raise SystemExit('Usage: python3 tools/screenpack/archive.py OUTPUT.zip')
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for name in files:
        path = root / 'data/MugenA' / name
        z.write(path, path.relative_to(root))
