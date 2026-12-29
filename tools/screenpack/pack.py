"""Export MugenA's artwork to indexed SFF v2 and PCM SND. No APK step."""
import base64
import functools
import http.server
import io
import pathlib
import shutil
import struct
import sys
import threading
import wave

import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ART = ROOT / 'docs/motif/menu-espelho'
DEST = ROOT / 'data/MugenA'


class Sprites:
    def __init__(self):
        self.keys = set()
        self.nodes = bytearray()
        self.palettes = bytearray()
        self.data = bytearray()

    def add(self, group, number, img, *, compress=False, axis_x=0):
        key = (group, number)
        if key in self.keys:
            raise ValueError(key)
        i = len(self.keys)
        self.keys.add(key)
        w, h = img.size
        # Index 0 is always a mask, including on fully opaque pages.
        rgba = img.convert('RGBA')
        indexed = rgba.convert('RGB').quantize(255, dither=Image.Dither.NONE)
        indices = np.asarray(indexed) + 1
        indices[np.asarray(rgba)[:, :, 3] < 100] = 0
        if not indices.any():
            raise ValueError(f'Empty sprite {key}')
        colors = np.asarray(indexed.getpalette(), dtype=np.uint8).reshape(-1, 3)
        pal = np.zeros((256, 4), dtype=np.uint8)
        pal[1:1+len(colors), :3] = colors
        pal[1:, 3] = 255
        self.palettes += struct.pack('<HHHHII', 1, i, 256, 0, len(self.data), 1024)
        self.data += pal.tobytes()
        pixels = indices.tobytes()
        if compress:
            encoded = rle8(indices)
            compress = len(encoded) < len(pixels)
            if compress:
                pixels = encoded
        self.nodes += struct.pack('<HHHHhhHBBIIHH', group, number, w, h, axis_x, 0, 0,
                                  2 if compress else 0, 8, len(self.data), len(pixels), i, 0)
        self.data += pixels
        self.data += bytes(-len(self.data) % 4)

    def save(self, name):
        header = bytearray(512)
        n = len(self.keys)
        struct.pack_into('<12sI8xI8x8I', header, 0, b'ElecbyteSpr', 0x02000100, 0x02000100,
                         512, n, 512+len(self.nodes), n, 512+len(self.nodes)+len(self.palettes),
                         len(self.data), 0, 0)
        (DEST/name).write_bytes(header+self.nodes+self.palettes+self.data)
        print(name, n, 'sprites')


def rle8(indices):
    pixels = indices.ravel()
    ends = np.flatnonzero(np.r_[pixels[1:] != pixels[:-1], True]) + 1
    data = bytearray(struct.pack('<I', len(pixels)))
    start = 0
    for end in ends.tolist():
        length = end - start
        color = int(pixels[start])
        runs, tail = divmod(length, 63)
        data.extend(bytes((0x7F, color)) * runs)
        if tail == 1 and (color & 0xC0) != 0x40:
            data.append(color)
        elif tail:
            data.extend((0x40 | tail, color))
        start = end
    return data


def sound():
    tones = [(960, 1440, .08), (660, 1320, .26), (620, 355, .15)]
    entries = []
    for i, (f1, f2, length) in enumerate(tones):
        t = np.arange(int(length*22050))/22050
        samples = (np.sin(t*f1*2*np.pi)+.6*np.sin(t*f2*2*np.pi))*np.exp(-5*t/length)
        wav = io.BytesIO()
        with wave.open(wav, 'wb') as w:
            w.setparams((1, 2, 22050, 0, 'NONE', ''))
            w.writeframes((samples*9200).astype('<i2').tobytes())
        entries.append((1, i, wav.getvalue()))
    for i, name in enumerate(('mirror-crack.wav', 'mirror-shatter.wav')):
        entries.append((2, i, (HERE/'sounds'/name).read_bytes()))
    data = bytearray(512)
    struct.pack_into('<12sIII', data, 0, b'ElecbyteSnd', 0x100, len(entries), 512)
    for i, (group, number, pcm) in enumerate(entries):
        nxt = len(data)+16+len(pcm) if i+1 < len(entries) else 0
        data += struct.pack('<4I', nxt, len(pcm), group, number) + pcm
    (DEST/'system.snd').write_bytes(data)


def expose_options(page):
    # Expose the local drawing functions only in the export page.
    options = (ART/'options.js').read_text().split('  return {prepare,reveal};')[0]
    page.add_script_tag(content=options.replace('const optionsView', 'window.exportOptions') + """
      return {section,category,heading,row:drawSettingRow,arrow,
              meter(n){section(2);state.master= Math.round(n*102/20)-1;meter();}};
    })();""")

def online_art(page):
    atlas = Sprites()
    for group, number, png in page.evaluate((HERE/'online.js').read_text()):
        atlas.add(group, number, Image.open(io.BytesIO(base64.b64decode(png))), compress=True)
    atlas.save('online-ui.sff')


def export(browser, url):
    sprites, font, online_font = Sprites(), Sprites(), Sprites()
    page = browser.new_page(viewport={'width': 1280, 'height': 720}, reduced_motion='reduce')
    page.goto(url)
    page.add_style_tag(content='body,main{background:transparent!important}.quadrinhos,.assembly{display:none}')
    sprites.add(1, 4, Image.open(io.BytesIO(page.screenshot(omit_background=True))))
    page.add_style_tag(content='.assembly{display:block}.scene{display:none}')
    clip = dict(x=270, y=0, width=740, height=720)
    mode_count = page.evaluate("modes.length")
    for i in range(mode_count):
        page.evaluate('i=>{position=target=i;draw(i)}', i)
        sprites.add(100, i, Image.open(io.BytesIO(page.screenshot(omit_background=True, clip=clip))))
    # Match TITLE_ROLL_STEPS in title.c. The same poses play in both directions.
    roll_steps = 8
    for i in range(mode_count):
        for step in range(1, roll_steps):
            page.evaluate('p=>{position=p;target=Math.round(p);draw(p)}', i + step / roll_steps)
            number = i * (roll_steps - 1) + step - 1
            image = Image.open(io.BytesIO(page.screenshot(omit_background=True, clip=clip)))
            sprites.add(120, number, image, compress=True)
    # Keep the wheel at its original scale. The extra 320 pixels per side
    # carry the departing wheel and debris beyond the 16:9 safe area.
    page.set_viewport_size(dict(width=1920, height=720))
    page.add_style_tag(content="main,svg.menu{overflow:visible} #burst{width:1920px;left:-320px}")
    page.evaluate("""() => {
      window.mesh=fracture();position=0;
      burst.width=1920;burst.height=720;burst.hidden=false;
      lens.setTransform(1,0,0,1,960,360);
      window.assembly=document.querySelector('.assembly');
      window.wheels=assembly.querySelectorAll('.wheel');
    }""")
    for i in range(33):
        page.evaluate("""t=>{
          lens.clearRect(-960,-360,1920,720);
          if(t<impact) approachMirror(t,window.wheels,window.assembly,window.mesh);
          else {
            if(!window.texture){
              window.texture=mirrorTexture();window.assembly.classList.add('broken');
            }
            scatter(window.mesh,t-impact,window.texture);
          }
        }""", 180+i*50)
        frame = Image.open(io.BytesIO(page.screenshot(omit_background=True))).convert('RGBA')
        # Trim transparent columns while retaining a common animation origin.
        left, _, right, _ = frame.getbbox()
        sprites.add(110, i, frame.crop((left, 0, right, 720)), compress=True, axis_x=320-left)
    page.set_viewport_size(dict(width=1280, height=720))
    page.add_script_tag(path=str(ART/'confronto.js'))
    for name, expose in [('versus', 'window.drawClash=clash;'),
                         ('victory', 'window.drawVictory=()=>{rays();scene.label=()=>{};headline(gold)};')]:
        code = (ART/(name+'.js')).read_text().split('  scene.ready(')[0]
        page.add_script_tag(content=code+expose+'})();')
    for group, number, png in page.evaluate((HERE/'art.js').read_text()):
        img = Image.open(io.BytesIO(base64.b64decode(png)))
        if group in (90, 91):
            atlas, w, h = (font, 20, 28) if group == 90 else (online_font, 60, 84)
            for i in range(33, 127):
                x, y = i % 16 * w, (i-32)//16 * h
                atlas.add(number, i, img.crop((x, y, x+w, y+h)), compress=group == 91)
        else:
            sprites.add(group, number, img)
    expose_options(page)
    online_art(page)
    page.add_script_tag(path=str(HERE/"controller.js"))
    ui = page.evaluate((HERE/'interface.js').read_text())
    interface = Sprites()
    for group, number, png in ui['images']:
        img = Image.open(io.BytesIO(base64.b64decode(png)))
        if group == 33:
            # Options, Online and the pad picker all anchor at (286, 50).
            bounds = img.getchannel('A').getbbox()
            if (img.size != (572, 102) or not bounds or bounds[1] == 0 or
                    bounds[3] == img.height or abs(bounds[1] + bounds[3] - 100) > 8):
                raise ValueError(f'Clipped or misaligned menu row {number}: {bounds}')
        interface.add(group, number, img)
    interface.save('interface.sff')
    (DEST/'panes.def').write_text(ui['config']+'\n', encoding='ascii')
    font.save('glass.sff')
    online_font.save('glass-online.sff')
    sprites.save('system.sff')
    sound()


if __name__ == '__main__':
    if '--sound-only' in sys.argv:
        sound()
        sys.exit(0)
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(ART))
    with http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = pw.chromium.launch(executable_path=shutil.which('chromium'))
        url = f'http://127.0.0.1:{server.server_port}/'
        if '--online-ui' in sys.argv:
            page = browser.new_page(viewport={'width': 1280, 'height': 720}, reduced_motion='reduce')
            page.goto(url)
            expose_options(page)
            online_art(page)
        else:
            export(browser, url)
        browser.close()
        server.shutdown()
