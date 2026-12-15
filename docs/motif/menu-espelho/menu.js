// Mesma ordem de title_item_defaults em src/motif.c.
// Cada modo aceita media: { type: "image" ou "video", src: "arquivo" }.
const modes = [
  { name: "Arcade" }, { name: "VS Mode" }, { name: "Team Arcade" },
  { name: "Team Versus" }, { name: "Team Co-op" }, { name: "Survival" },
  { name: "Survival Co-op" }, { name: "Training" }, { name: "Watch" },
  { name: "Online" }, { name: "Options" }, { name: "Exit" }
];
const svg = document.querySelector(".menu");
const items = document.querySelector("#items");
const mediaWindow = document.querySelector("#glass");
const letters = document.querySelector("#letters");
const wrap = n => (n % modes.length + modes.length) % modes.length;
const wheelOffset = delta => wrap(delta + modes.length / 2) - modes.length / 2;
const stepAngle = 23;
const radius = 285;
const innerEdge = 54;
const outerEdge = 332;
let target = new URLSearchParams(location.search).get('mode')==='options' ? modes.findIndex(m => m.name === 'Options') : 0;
let position = target;
let frame = 0;

function node(parent, tag, attrs) {
  const el = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attrs)) el.setAttribute(name, value);
  parent.append(el);
  return el;
}
for (const [letter, path] of Object.entries(letterShapes)) {
  node(letters, "path", { id: "glyph-" + letter, d: path, "fill-rule": "evenodd" });
}

function makeWord(parent, title) {
  const id = "word-" + title.replaceAll(/[^a-z0-9]/gi, "");
  const source = node(letters, "g", { id });
  let width = 0;
  for (const letter of title.toUpperCase()) {
    if (letter === " ") { width += 3.1; continue; }
    node(source, "use", { href: "#glyph-" + letter, x: width });
    width += (letterWidths[letter] || 7) + 1;
  }
  const group = node(parent, "g", { "pointer-events": "none" });
  const centered = node(group, "g", { transform: 'skewX(-11) translate(' + (-width / 2 + 1) + ' -5)' });
  const shadow = node(centered, "use", { href: "#" + id, x: .55, y: .7 });
  const ink = node(centered, "use", { href: "#" + id });
  return { group, shadow, ink, width };
}

// A faixa mantém largura ao virar sobre os polos. Cada lateral percorre
// uma elipse própria; as duas chegam ao equador nas posições originais.
function poleX(edge) {
  const across = (edge - innerEdge) / (outerEdge - innerEdge);
  return 594 + 98 * across;
}
function arcRadius(edge) {
  return 640 + edge - poleX(edge);
}
function point(edge, angle) {
  const a = angle * Math.PI / 180;
  return [poleX(edge) + arcRadius(edge) * Math.cos(a), 415 + radius * Math.sin(a)];
}
function band(lo, hi, inner, outer) {
  return 'M' + point(inner, lo) + 'L' + point(outer, lo) +
    'A' + arcRadius(outer) + ' ' + radius + ' 0 0 1 ' + point(outer, hi) +
    'L' + point(inner, hi) + 'A' + arcRadius(inner) + ' ' + radius + ' 0 0 0 ' + point(inner, lo) + 'Z';
}
// O verso gira no mesmo eixo das opções. A projeção vem depois da rotação.
const wheelRing = document.querySelector("#ring");
wheelRing.setAttribute("transform", `translate(${poleX(innerEdge)} 415) scale(${arcRadius(innerEdge)/radius} 1)`);
const ringSeams = document.querySelector("#ring-seams");
const rail = document.querySelector("#rail");
const wheelBacking = band(-90, 90, innerEdge, outerEdge);
const castShadow = document.querySelector("#cast-shadow");
node(castShadow, "path", {
  d: wheelBacking, fill: "#07121f", opacity: ".56", transform: "translate(-16 9)", filter: "url(#penumbra)"
});
node(castShadow, "path", { d: wheelBacking, fill: "#081523", opacity: ".45", transform: "translate(-5 3)" });
node(rail, "path", { d: wheelBacking, fill: "#172338", stroke: "#101829", "stroke-width": 2 });

const rows = modes.map((mode, i) => {
  const g = node(items, "g", { class: "item", role: "option", id: "mode-" + i, "aria-label": mode.name });
  const bevel = node(g, "path", { stroke: "#101829", "stroke-width": 2, "stroke-linejoin": "round" });
  const face = node(g, "path", {});
  const grain = node(g, "path", { fill: "url(#face-dots)", opacity: ".46" });
  const stripes = node(g, "path", {});
  const word = makeWord(g, mode.name);
  g.addEventListener("click", () => {
    if (leaving || performance.now() < ignoreClickUntil) return;
    if (i === wrap(target)) openMode();
    else move(wheelOffset(i - target));
  });
  return { g, bevel, face, grain, stripes, word };
});

function draw(wheelPosition = position) {
  ringSeams.setAttribute("transform", `rotate(${-wheelPosition * stepAngle})`);
  rows.forEach(({ g, bevel, face, grain, stripes, word }, i) => {
    const offset = wheelOffset(i - wheelPosition);
    const angle = offset * stepAngle;
    const low = Math.max(-90, angle - stepAngle / 2);
    const high = Math.min(90, angle + stepAngle / 2);
    const active = i === wrap(target);
    g.setAttribute("aria-selected", active);
    g.style.display = low + .4 < high ? "" : "none";
    if (g.style.display === "none") return;
    const front = Math.max(0, Math.cos(angle * Math.PI / 180));
    const muted = front < .55;
    const outline = band(low, high, innerEdge, outerEdge);
    bevel.setAttribute("d", outline);
    bevel.setAttribute("fill", active ? "#c54333" : muted ? "#263650" : "#556586");
    face.setAttribute("d", band(low + .12, high - .24, 57, outerEdge - 5));
    face.setAttribute("fill", active ? "#f7c763" : muted ? "#1d2b43" : "#2e4163");
    grain.setAttribute("d", band(low + .12, high - .24, outerEdge - 49, outerEdge - 5));
    grain.style.color = active ? "#c5693c" : "#16253d";
    const lip = Math.min(high - .13, low + .62);
    stripes.setAttribute("d", band(low + .1, lip, 63, outerEdge - 9));
    stripes.setAttribute("fill", active ? "#ffe8a8" : "#7790a3");
    const [x, y] = point((innerEdge + outerEdge) / 2, angle);
    const size = Math.min(active ? 3.5 : 2.7, 187 / word.width);
    word.group.setAttribute("transform", 'translate(' + x + ' ' + y + ') scale(' + size * front + ' ' + size * front + ')');
    word.ink.setAttribute("fill", active ? "#172038" : muted ? "#8e9ca6" : "#eee3c6");
    word.shadow.setAttribute("fill", active ? "#eb814a" : "#131d32");
  });
  svg.setAttribute("aria-activedescendant", "mode-" + wrap(target));
}

function changeMedia() {
  const media = modes[wrap(target)].media;
  mediaWindow.replaceChildren();
  if (!media) return;
  const el = document.createElement(media.type === "video" ? "video" : "img");
  if (media.type === "video") el.muted = el.loop = el.autoplay = el.playsInline = true;
  else el.alt = "";
  el.src = media.src;
  mediaWindow.append(el);
}

function move(delta) {
  if (!delta) return;
  target += delta;
  changeMedia();
  cancelAnimationFrame(frame);
  const start = position;
  const began = performance.now();
  const duration = matchMedia("(prefers-reduced-motion: reduce)").matches ? 0 : 220;
  function animate(now) {
    const t = duration ? Math.min(1, (now - began) / duration) : 1;
    position = target + (start - target) * (1 - t) ** 3;
    draw();
    if (t < 1) frame = requestAnimationFrame(animate);
  }
  frame = requestAnimationFrame(animate);
}

// A seleção permite visualizar o HUD sem iniciar uma partida.
let leaving = false;
function openMode() {
  const i = wrap(target);
  if (leaving || ['Online', 'Exit'].includes(modes[i].name)) return;
  const options = modes[i].name === 'Options';
  const count = [2,3,4,6].includes(i) ? 2 : 1;
  leaving = true;
  drag = null;
  cancelAnimationFrame(frame);
  position = target;
  draw();
  svg.blur();
  const destination = options ? 'options.html' : 'selecao.html?times=' + count;
  const ready = (options ? optionsView.prepare() : prepareSelection(count)).then(() => true, () => false);
  playMirrorBreak(ready, prepared => {
    if (!prepared) return location.assign(destination);
    mediaWindow.querySelector('video')?.pause();
    // Nos arquivos locais o navegador pode limitar o histórico ao próprio HTML.
    try {
      history.pushState(null, '', destination);
    } catch {
      history.pushState(null, '', '#' + destination);
    }
    window.addEventListener('popstate', () => location.reload(), {once:true});
    if (options) optionsView.reveal();
    else revealSelection();
  }).catch(() => location.assign(destination));
}
document.addEventListener("keydown", event => {
  if (leaving) return;
  if (event.key === "Enter" && !event.repeat) {
    event.preventDefault();
    openMode();
    return;
  }
  if (!["ArrowDown", "ArrowUp"].includes(event.key)) return;
  event.preventDefault();
  move(event.key === "ArrowDown" ? 1 : -1);
});
let drag = null;
let ignoreClickUntil = 0;
svg.addEventListener("pointerdown", event => {
  if (!leaving && event.isPrimary && event.button === 0) drag = { y: event.clientY, id: event.pointerId };
});
window.addEventListener("pointerup", event => {
  if (event.pointerId !== drag?.id) return;
  const distance = event.clientY - drag.y;
  drag = null;
  if (Math.abs(distance) < Math.max(12, svg.clientHeight * .045)) return;
  ignoreClickUntil = performance.now() + 350;
  move(distance < 0 ? 1 : -1);
});
window.addEventListener("pointercancel", () => { drag = null; });
draw();
changeMedia();
