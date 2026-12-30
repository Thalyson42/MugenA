// Standalone artwork for the Online menu. Keep the Options and select rows intact.
() => {
  const images = [];
  function clear() {
    ctx.canvas.width = 1280;
    ctx.canvas.height = 720;
    ctx.lineJoin = 'round';
    sparkles = [];
    panes = [];
  }
  function save(group, number, x, y, w, h) {
    const crop = document.createElement('canvas');
    crop.width = w;
    crop.height = h;
    crop.getContext('2d').drawImage(ctx.canvas, -x, -y);
    images.push([group, number, crop.toDataURL().split(',')[1]]);
  }
  const ui = window.exportOptions;
  ui.section(0);
  for (let i = 0; i < 2; i++) {
    clear();
    ui.row({name:''}, i, 337, false);
    save(0, i, 354, 287, 572, 102);
  }
  for (const [i, letter, color] of [[0,'A',gold],[1,'B',blue],[2,'Z',blue]]) {
    clear();
    pageButton(26, letter, color);
    save(1, i, 0, 0, 52, 52);
  }
  for (const [i, angle] of [[3,Math.PI],[4,0],[5,-Math.PI/2],[6,Math.PI/2]]) {
    clear();
    ctx.save();
    ctx.translate(20, 20);
    ctx.rotate(angle);
    ui.arrow(0, 0, 1, blue);
    ctx.restore();
    save(1, i, 0, 0, 40, 40);
  }
  clear();
  type('ONLINE', 148, 32, 48, gold, 280, 0, .2);
  save(2, 0, 0, 0, 296, 68);
  return images;
}
