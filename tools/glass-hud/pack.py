"""Build the test APK's indexed SFF from the project's HTML canvas artwork."""
import base64
import functools
import http.server
import pathlib
import shutil
import struct
import threading
import zlib
from playwright.sync_api import sync_playwright

here = pathlib.Path(__file__).resolve().parent
root = here.parents[1]
handler = functools.partial(http.server.SimpleHTTPRequestHandler,
                            directory=str(root / 'docs/motif/menu-espelho'))
with http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler) as server, sync_playwright() as pw:
    threading.Thread(target=server.serve_forever, daemon=True).start()
    browser = pw.chromium.launch(executable_path=shutil.which('chromium'))
    page = browser.new_page(reduced_motion='reduce')
    page.goto(f'http://127.0.0.1:{server.server_port}/fight.html')
    page.wait_for_selector('#targets button')
    sprites = page.evaluate((here / 'export.js').read_text())
    browser.close()
    server.shutdown()

n = len(sprites)
nodes, pals, data = bytearray(), bytearray(), bytearray()
for i, (group, key, w, h, colors, pixels) in enumerate(sprites):
    pals += struct.pack('<HHHHII', 1, i, 256, 0, len(data), 1024)
    data += base64.b64decode(colors)
    nodes += struct.pack('<HHHHhhHBBIIHH', group, key, w, h, 0, 0, 0, 0, 8, len(data), w*h, i, 0)
    data += base64.b64decode(pixels)
    data += bytes(-len(data) % 4)
header = bytearray(512)
struct.pack_into('<12sI8xI8x8I', header, 0, b'ElecbyteSpr', 0x02000100, 0x02000100,
                 512, n, 512+len(nodes), n, 512+len(nodes)+len(pals), len(data), 0, 0)
sff = header + nodes + pals + data
(here / 'glass.sff.z').write_bytes(struct.pack('<I', len(sff)) + zlib.compress(sff, 9))
print(n, 'sprites,', len(sff), 'bytes before compression')
