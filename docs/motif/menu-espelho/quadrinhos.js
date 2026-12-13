// A página se repete na diagonal, sobre uma malha de 1360 × 5440.
const comicSize = {width: 1360, height: 5440, pageWidth: 1280};
const comicRows = [3, 3, 3, 3, 4, 4, 4, 3, 3, 4, 4, 3, 3];

function comicFrames(photos) {
  const {pageWidth, height} = comicSize;
  const gutter = 12, border = 3, inset = 10;
  let next = 0;
  const rows = comicRows.map(count => {
    const ratios = photos.slice(next, next + count).map(photo => photo.width / photo.height);
    next += count;
    const gaps = (count - 1) * gutter + 2 * border * count;
    const naturalHeight = (pageWidth - 2 * inset - gaps) / ratios.reduce((a, b) => a + b, 0);
    return {ratios, gaps, naturalHeight};
  });
  if (next !== photos.length) throw new Error('Missing comic panels');
  const totalHeight = rows.reduce((sum, row) => sum + row.naturalHeight, 0);
  const scale = Math.min(1, (height - rows.length * (gutter + 2 * border)) / totalHeight);
  const rowGap = (height - totalHeight * scale) / rows.length;
  let y = rowGap / 2;
  return rows.flatMap(({ratios, gaps, naturalHeight}, row) => {
    const h = naturalHeight * scale;
    const w = (pageWidth - 2 * inset - gaps) * scale + gaps;
    const slack = (pageWidth - w) / 2;
    let x = slack + (row % 2 ? 1 : -1) * Math.min(12, slack - 4);
    const frames = ratios.map(ratio => {
      const frame = {x: x + border, y, w: h * ratio, h, border};
      x += frame.w + 2 * border + gutter;
      return frame;
    });
    y += h + rowGap;
    return frames;
  });
}

let comicStripPromise;
function renderComicStrip() {
  if (comicStripPromise) return comicStripPromise;
  comicStripPromise = (async () => {
    const photos = await Promise.all(Array.from({length: 44}, async (_, index) => {
      const photo = new Image();
      photo.src = 'quadros/' + String(index + 1).padStart(2, '0') + '.webp';
      await photo.decode();
      return photo;
    }));
    const {width, height, pageWidth} = comicSize;
    const strip = document.createElement('canvas');
    strip.width = width;
    strip.height = height;
    const ctx = strip.getContext('2d', {alpha: false});
    ctx.fillStyle = '#e9e6de';
    ctx.fillRect(0, 0, width, height);
    const frames = comicFrames(photos);

    // Em coordenadas da página, (1280,-320) vira (1360,0), e
    // (0,5440) vira (-1360,5440). As cópias cobrem as emendas do loop.
    for (let col = -1; col <= 2; col++) {
      for (let row = -1; row <= 1; row++) {
        ctx.setTransform(1, .25, -.25, 1, (col - row) * width, row * height);
        frames.forEach(({x, y, w, h, border}, index) => {
          ctx.fillStyle = '#161619';
          ctx.fillRect(x - border, y - border, w + 2 * border, h + 2 * border);
          ctx.drawImage(photos[index], x, y, w, h);
        });
      }
    }
    return strip;
  })();
  return comicStripPromise;
}

const comicPage = document.querySelector('.pagina');
if (comicPage && !matchMedia('(prefers-reduced-motion: reduce)').matches) {
  renderComicStrip().then(strip => {
    const measure = units => (units / 12.8) + 'cqw';
    comicPage.style.backgroundImage = 'url(' + strip.toDataURL('image/webp', .95) + ')';
    comicPage.style.backgroundSize = measure(strip.width) + ' ' + measure(strip.height);
    // Mesma direção e velocidade do motif, em unidades de 1280 × 720.
    comicPage.animate([
      {backgroundPosition: '0 0'},
      {backgroundPosition: measure(-9 * strip.width) + ' ' + measure(3 * strip.height)}
    ], {duration: 27200 * 1000 / 60, iterations: Infinity});
  }).catch(error => console.error('Fundo do Espelho:', error));
}
