// Mesma ordem de title_item_defaults em src/motif.c.
// Quando a arte chegar, cada entrada aceita media: { type: "image" ou "video", src: "arquivo" }.
const modes = [
  { name: "Arcade" }, { name: "VS Mode" }, { name: "Team Arcade" },
  { name: "Team Versus" }, { name: "Team Co-op" }, { name: "Survival" },
  { name: "Survival Co-op" }, { name: "Training" }, { name: "Watch" },
  { name: "Options" }, { name: "Exit" }
];

const svg = document.querySelector(".menu");
const items = document.querySelector("#items");
const rail = document.querySelector("#rail");
const glass = document.querySelector("#glass");
const stepAngle = 17;
const wrap = n => (n % modes.length + modes.length) % modes.length;
let target = 0;
let position = 0;
let frame = 0;

function node(parent, tag, attrs) {
  const element = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attrs)) element.setAttribute(name, value);
  parent.append(element);
  return element;
}

// Each row spans two concentric elliptical arcs along the right edge of the glass.
function point(rx, ry, degrees) {
  const a = degrees * Math.PI / 180;
  return [335 + rx * Math.cos(a), 285 + ry * Math.sin(a)];
}

function segment(lo, hi, innerX, innerY, outerX, outerY) {
  return `M${point(innerX, innerY, lo)} L${point(outerX, outerY, lo)}
    A${outerX} ${outerY} 0 0 1 ${point(outerX, outerY, hi)}
    L${point(innerX, innerY, hi)} A${innerX} ${innerY} 0 0 0 ${point(innerX, innerY, lo)} Z`;
}

const edge = 43;
const rim = segment(-edge - 1, edge + 1, 180, 162, 445, 206);
node(rail, "path", { d: rim, transform: "translate(2 5)", fill: "#070b19", stroke: "#070b19", "stroke-width": 5 });
node(rail, "path", { d: rim, fill: "url(#gold)", stroke: "#241321", "stroke-width": 2.4 });
document.querySelector("#window-path").setAttribute("d", segment(-edge, edge, 184, 163, 441, 203));

const rows = modes.map((mode, i) => {
  const g = node(items, "g", { class: "item", role: "option", id: "mode-" + i, "aria-label": mode.name });
  const face = node(g, "path", { stroke: "#121427", "stroke-width": 2.6 });
  const texture = node(g, "path", { fill: "url(#dots)", opacity: ".30" });
  const line = node(g, "path", { fill: "none", "stroke-width": 1 });
  const label = node(g, "text", { stroke: "#11152a", "stroke-width": 2.5, "paint-order": "stroke" });
  label.textContent = mode.name.toUpperCase();
  g.addEventListener("click", () => {
    const distance = wrap(i - wrap(target) + 5) - 5;
    move(distance);
  });
  return { g, face, texture, line, label };
});

function draw() {
  rows.forEach(({ g, face, texture, line, label }, i) => {
    const offset = wrap(i - position + 5.5) - 5.5;
    const angle = offset * stepAngle;
    const active = i === wrap(target);
    g.style.display = Math.abs(offset) < 3.1 ? "" : "none";
    g.setAttribute("aria-selected", active);
    if (g.style.display === "none") return;
    const d = segment(angle - 8.35, angle + 8.35, 185, 163, 440, 202);
    face.setAttribute("d", d);
    face.setAttribute("fill", active ? "url(#hot)" : "url(#navy)");
    texture.setAttribute("d", segment(angle - 7.8, angle + 7.8, 397, 195, 438, 201));
    line.setAttribute("d", segment(angle - 7.45, angle + 7.45, 189, 164, 436, 201));
    line.setAttribute("stroke", active ? "#ffe386" : "#69809b");
    const [x, y] = point(309, 182, angle);
    label.setAttribute("transform", `translate(${x} ${y}) rotate(${angle * .15}) skewX(-5)`);
    label.setAttribute("font-size", active ? 27 : 18.5);
    label.setAttribute("fill", active ? "#fff4a5" : "#f2eddb");
  });
  svg.setAttribute("aria-activedescendant", "mode-" + wrap(target));
}

function changeMedia() {
  const media = modes[wrap(target)].media;
  glass.replaceChildren();
  if (!media) return;
  const layer = document.createElement(media.type === "video" ? "video" : "img");
  if (media.type === "video") {
    layer.muted = layer.loop = layer.autoplay = layer.playsInline = true;
  } else {
    layer.alt = "";
  }
  layer.src = media.src;
  glass.append(layer);
}

function move(delta) {
  if (!delta) return;
  target += delta;
  changeMedia();
  cancelAnimationFrame(frame);
  const start = position;
  const began = performance.now();
  const duration = matchMedia("(prefers-reduced-motion: reduce)").matches ? 0 : 190;
  function animate(now) {
    const t = duration ? Math.min(1, (now - began) / duration) : 1;
    position = target + (start - target) * (1 - t) ** 3;
    draw();
    if (t < 1) frame = requestAnimationFrame(animate);
  }
  frame = requestAnimationFrame(animate);
}

document.addEventListener("keydown", event => {
  if (!["ArrowDown", "ArrowUp"].includes(event.key)) return;
  event.preventDefault();
  move(event.key === "ArrowDown" ? 1 : -1);
});
draw();
changeMedia();
