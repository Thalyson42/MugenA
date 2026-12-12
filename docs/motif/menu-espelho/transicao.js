// A janela do menu segue o espaço local do espelho. A explosão usa o plano
// da câmera em 1280 × 720, com a origem no centro da tela.
const film = document.querySelector('#film');
const coating = film.getContext('2d');
const surface = new Path2D();
surface.arc(268, 268, 268, 0, 2*Math.PI);
coating.scale(2, 2);
coating.clip(surface);
const burst = document.querySelector('#burst');
const lens = burst.getContext('2d');
const magnification = 3;
const crossing = 570;
const departure = crossing + 261;
let reflectionFrame;
let lastPolish = -Infinity;

function polish(time) {
  coating.clearRect(0, 0, 536, 536);
  glassFilm(coating, 0, 0, 536, 536);
  coating.strokeStyle = '#adf5ff52';
  coating.lineWidth = 7;
  coating.stroke(surface);
  if (reduce.matches) return;
  sweep(coating, time, [surface]);
  for (const [x,y,phase] of [[88,89,0], [42,391,2.3], [231,526,4.5]]) {
    const intensity = Math.max(0, Math.sin(time * .0024 + phase)) ** 10;
    if (intensity > .01) star(coating, x, y, 12 * intensity, time * .0004);
  }
}
function reflectMenu(time) {
  if (reduce.matches || time-lastPolish >= 32) {
    polish(time);
    lastPolish=time;
  }
  if (!reduce.matches) reflectionFrame = requestAnimationFrame(reflectMenu);
}
reflectMenu(0);
reduce.addEventListener('change', () => {
  cancelAnimationFrame(reflectionFrame);
  if (!leaving) reflectMenu(performance.now());
});

function progress(value, start, end) {
  return Math.max(0, Math.min(1, (value-start)/(end-start)));
}
function smooth(t) {
  return t*t*(3-2*t);
}

// Cada junção pertence a todos os cacos que a tocam. A mesma malha desenha
// as trincas no vidro inteiro e os contornos das peças depois do impacto.
function fracture() {
  const origin = [-155, 28];
  let seed = 129;
  const random = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  const rays = [-.72, .41];
  for (let a=.61; a<5.43; a+=.12+random()*.32) rays.push(a);
  const rings = [0, 19, 64, 319, 527, 1060].map(radius =>
    rays.map((angle,i) => {
      if (radius === 0) return origin;
      // A abertura entre os dois primeiros raios forma o caco que cruza a lente.
      const fixed = i < 2 && (radius === 64 || radius === 319);
      const distance = fixed ? radius : radius*(.72 + random()*.46);
      const a = fixed ? angle : angle+(random()-.5)*.1;
      return [origin[0]+distance*Math.cos(a), origin[1]+distance*Math.sin(a)];
    })
  );
  const pieces = [];
  function piece(points, lead=false) {
    const x = points.reduce((sum,p) => sum + p[0], 0) / points.length;
    const y = points.reduce((sum,p) => sum + p[1], 0) / points.length;
    const angle = Math.atan2(y-origin[1], x-origin[0]) + (random()-.5)*.64;
    const speed = 82 + 470*random();
    pieces.push({
      x, y, points, lead,
      vx: Math.cos(angle)*speed, vy: Math.sin(angle)*speed - 70,
      pitch: (random()-.5)*8, yaw: (random()-.5)*8, roll: (random()-.5)*5,
      duration: lead ? crossing : 395 + random()*510,
      tint: random()
    });
  }
  for (let ring=0; ring<rings.length-1; ring++) {
    rays.forEach((_,i) => {
      const next = (i+1)%rays.length;
      const a=rings[ring][i], b=rings[ring+1][i], c=rings[ring+1][next], d=rings[ring][next];
      if (ring===0) piece([a,b,c]);
      else if (ring===2 && i===0) piece([a,b,c,d],true);
      else if (random()<.45) {
        piece([a,b,d]);
        piece([d,b,c]);
      } else piece([a,b,c,d]);
    });
  }
  pieces.sort((a,b) => b.duration-a.duration || a.tint-b.tint);
  return {origin, pieces};
}

function crackGlass(mesh, amount) {
  const [x,y] = mesh.origin;
  lens.save();
  lens.beginPath();
  lens.arc(x,y,990*amount,0,Math.PI*2);
  lens.clip();
  // A luz pega apenas um dos dois lados da fissura.
  for (const shard of mesh.pieces) {
    const path = loop(shard.points);
    lens.strokeStyle='#040f25';
    lens.lineWidth=3.5;
    lens.stroke(path);
    lens.fillStyle=shard.tint>.5 ? '#b3f6ff18' : '#010c2623';
    lens.fill(path);
    lens.save();
    lens.translate(1.3,-1.1);
    lens.lineWidth=shard.tint*1.7+.45;
    lens.strokeStyle=shard.tint<.28?'#93d9fc9c':'#e3ffff';
    lens.stroke(path);
    lens.restore();
  }
  star(lens,x,y,9 + 44*(1-amount));
  lens.restore();
}

// Congela a mídia no instante da ruptura. Cada face leva o seu recorte.
function mirrorTexture() {
  const texture = document.createElement('canvas');
  texture.width = texture.height = film.width;
  const c = texture.getContext('2d');
  const tint = c.createLinearGradient(0,0,texture.width*.6,texture.height);
  tint.addColorStop(0,'#28586e');
  tint.addColorStop(.55,'#183749');
  tint.addColorStop(1,'#112335');
  c.fillStyle = tint;
  c.fillRect(0,0,texture.width,texture.height);
  const media = document.querySelector('#glass > *');
  if (media) {
    const w = media.videoWidth || media.naturalWidth;
    const h = media.videoHeight || media.naturalHeight;
    if (w && h) {
      const crop = Math.min(w,h);
      c.drawImage(media,(w-crop)/2,(h-crop)/2,crop,crop,0,0,texture.width,texture.height);
    }
  }
  c.drawImage(film,0,0);
  return texture;
}

function fly(shard, elapsed, texture) {
  const {x,y,lead,points,tint} = shard;
  const u = elapsed / shard.duration;
  if (lead ? elapsed>departure : u>=1) return;
  const approach = Math.min(u,1);
  const pass = smooth(progress(elapsed,crossing,departure));
  // Rotação nos três eixos antes da projeção em perspectiva.
  const pitch = lead ? -.27 * approach : shard.pitch*u;
  const yaw = lead ? .22 * approach : shard.yaw*u;
  const spin = lead ? -.29*approach + .13*pass : shard.roll*u;
  const cp=Math.cos(pitch), sp=Math.sin(pitch), cy=Math.cos(yaw), sy=Math.sin(yaw);
  const cs=Math.cos(spin), ss=Math.sin(spin);
  const ax=cs*cy, ay=ss*cy, bx=cs*sp*sy-ss*cp, by=ss*sp*sy+cs*cp;
  const centerX = lead ? x*(1-approach) + 264*pass : x + shard.vx*u;
  const centerY = lead ? y*(1-approach) - 80*pass : y + shard.vy*u + 144*u*u;
  const depth = lead ? 1-.94*approach : 1-u;
  const projected = points.map(([px,py])=>{
    const dx=px-x, dy=py-y;
    const z=Math.max(.025,depth+(dx*sy-dy*sp*cy)/3000);
    return [(centerX+ax*dx+bx*dy)/z,(centerY+ay*dx+by*dy)/z];
  });
  if (projected.every(([a])=>a>670) || projected.every(([a])=>a< -670) ||
      projected.every(([,b])=>b>390) || projected.every(([,b])=>b< -390)) return;
  const face = loop(projected);
  lens.save();
  lens.lineJoin='round';
  lens.strokeStyle='#06152b';
  lens.lineWidth=4+2*approach;
  lens.stroke(face);
  lens.save();
  lens.clip(face);
  lens.fillStyle='#194767';
  lens.fill(face);
  const scale = 1/depth;
  lens.save();
  lens.translate(centerX*scale, centerY*scale);
  lens.transform(ax*scale,ay*scale,bx*scale,by*scale,0,0);
  const radius = magnification*268;
  lens.drawImage(texture,-radius-x,-radius-y,radius*2,radius*2);
  lens.restore();
  const reflection = Math.abs(Math.sin(yaw*1.8+pitch+.1));
  lens.globalAlpha = lead ? .94*approach**3 : .08+reflection*.78;
  const offset = lead ? 480-1030*pass : centerX*scale-140;
  const glaze=lens.createLinearGradient(offset-540,-320,offset+310,200);
  glaze.addColorStop(0,'#23568c');
  glaze.addColorStop(.32,'#70ccef');
  glaze.addColorStop(.33,'#dcffff');
  glaze.addColorStop(.46,'#b8f3ff');
  glaze.addColorStop(.47,'#75c9ef');
  glaze.addColorStop(.51,'#fff');
  glaze.addColorStop(.52,'#7cd9ff');
  glaze.addColorStop(1,'#214c81');
  lens.fillStyle=glaze;
  lens.fill(face);
  lens.restore();
  lens.lineWidth=Math.min(10,1.6*scale);
  lens.strokeStyle=reflection>.6?'#fff':'#97dfff';
  lens.stroke(face);
  const middleX=centerX*scale, middleY=centerY*scale;
  projected.forEach(([a,b],i)=>{
    const next=projected[(i+1)%points.length];
    const cut=[a+(middleX-a)*.072,b+(middleY-b)*.072];
    lens.fillStyle=(i%2===0)?'#f4ffffba':'#b2edff53';
    lens.fill(loop([[a,b],cut,next]));
  });
  if(tint>.64) star(lens,...projected[0],Math.min(16,4*scale),spin);
  lens.restore();
}

// O golpe abre uma cavidade escura atrás do vidro. A passagem do caco
// central cobre a tela inteira antes de revelar a próxima cena.
function scatter(mesh,elapsed,texture) {
  if (elapsed<=crossing) {
    lens.fillStyle='#050d23';
    lens.fillRect(-640,-360,1280,720);
    lens.save();
    lens.translate(...mesh.origin);
    for (let i=0;i<62;i++){
      lens.rotate(2.4);
      const start = 42 + ((i*31 + elapsed*.55)%380);
      lens.fillStyle=i%5===0?'#52c7fc96':'#27588b6e';
      lens.fill(loop([[start,0],[990,-(i%9+1)*3],[990,2]]));
    }
    lens.restore();
  }
  for (const piece of mesh.pieces) if (!piece.lead) fly(piece,elapsed,texture);
  fly(mesh.pieces.find(piece=>piece.lead),elapsed,texture);
}

function approachMirror(elapsed, wheels, assembly, mesh) {
  const turn=progress(elapsed,0,515);
  if(turn<1) {
    const spin=turn*turn;
    // O eixo avança para a direita ao mesmo tempo que a faixa gira.
    for(const wheel of wheels) {
      wheel.style.transform='translateX('+(1140*spin)+'px) rotate('+(175*spin)+'deg)';
    }
  } else {
    for(const wheel of wheels) wheel.style.display='none';
  }
  const zoom=smooth(progress(elapsed,235,896));
  const scale=1.12+(magnification-1.12)*zoom;
  // Compensa a distância entre o centro da roleta e o do vidro.
  const offset = (25*scale*zoom-25)/12.8;
  assembly.style.transform='translate('+offset+'%,-7.638889%) scale('+scale+')';
  if (elapsed>=830) {
    const amount=progress(elapsed,830,1120);
    lens.save();
    lens.translate(25*scale*(zoom-1),0);
    lens.scale(scale/magnification,scale/magnification);
    crackGlass(mesh,1-(1-amount)**2);
    lens.restore();
  }
}

async function playMirrorBreak(ready, reveal) {
  cancelAnimationFrame(reflectionFrame);
  const main = document.querySelector('main');
  const wheels = main.querySelectorAll('.wheel');
  const assembly = main.querySelector('.assembly');
  main.classList.add('departing');
  if (reduce.matches) {
    reveal(await ready);
    main.classList.remove('departing');
    return;
  }

  const mesh = fracture();
  burst.width = Math.round(1280*resolution);
  burst.height = Math.round(720*resolution);
  lens.setTransform(burst.width/1280,0,0,burst.height/720,burst.width/2,burst.height/2);
  burst.hidden=false;
  const impact=1190;
  const cut=impact+crossing;
  let texture, switched=false;
  let elapsed=0, last=performance.now();
  // Limita o salto de tempo após uma aba em segundo plano e garante
  // um quadro com a lente coberta mesmo em aparelhos mais lentos.
  while (elapsed<impact+910) {
    const now=await new Promise(requestAnimationFrame);
    elapsed+=Math.min(50,Math.max(0,now-last));
    last=now;
    lens.clearRect(-641,-361,1282,722);
    if(elapsed<impact) {
      approachMirror(elapsed,wheels,assembly,mesh);
      continue;
    }
    if(!texture) {
      texture=mirrorTexture();
      assembly.style.visibility='hidden';
    }
    if(!switched && elapsed>=cut) {
      elapsed=cut;
      scatter(mesh,crossing,texture);
      reveal(await ready);
      switched=true;
      last=performance.now();
      continue;
    }
    scatter(mesh,elapsed-impact,texture);
  }
  burst.hidden=true;
  burst.width=burst.height=1;
  main.classList.remove('departing');
}
