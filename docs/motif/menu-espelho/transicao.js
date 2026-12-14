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
const magnification = 1.38;
const paneRadius = magnification * 268;
// Tempos em ms. O voo começa na ruptura e tem seu próprio relógio.
const crackStart = 640;
const impact = 1270;
const crossing = 510;
const departure = crossing + 155;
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
  const origin = [-90, 18];
  let seed = 129;
  const random = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  const rays = [-.72, .41];
  for (let a=.61; a<5.43; a+=.12+random()*.32) rays.push(a);
  // Interseção de cada raio com a borda circular, a partir da batida fora do centro.
  const rings = [0, .065, .19, .55, .79, 1].map(fraction =>
    rays.map((angle,i) => {
      if (!fraction) return origin;
      const a = angle + (random()-.5)*.09;
      const dx = Math.cos(a), dy = Math.sin(a);
      const along = origin[0]*dx + origin[1]*dy;
      const edge = Math.sqrt(paneRadius**2 - (origin[0]*dy-origin[1]*dx)**2) - along;
      let distance = fraction * edge;
      if (fraction!==1) distance *= .85 + random()*.28;
      if (i < 2 && fraction===.19) distance = 48;
      if (i < 2 && fraction===.55) distance = 220;
      return [origin[0]+distance*dx, origin[1]+distance*dy];
    })
  );
  const pieces = [];
  function piece(points, lead=false) {
    const x = points.reduce((sum,p) => sum + p[0], 0) / points.length;
    const y = points.reduce((sum,p) => sum + p[1], 0) / points.length;
    const angle = Math.atan2(y-origin[1], x-origin[0]) + (random()-.5)*.64;
    const speed = 185 + 690*random();
    pieces.push({
      x, y, points, lead,
      vx: Math.cos(angle)*speed, vy: Math.sin(angle)*speed - 70,
      pitch: (random()-.5)*13, yaw: (random()-.5)*13, roll: (random()-.5)*10,
      duration: lead ? crossing : 310 + random()*440,
      tint: random()
    });
  }
  // Bifurcação da trinca entre o caco principal e a borda direita.
  const fork=[181,-48];
  for (let ring=0; ring<rings.length-1; ring++) {
    rays.forEach((_,i) => {
      const next = (i+1)%rays.length;
      const a=rings[ring][i], b=rings[ring+1][i], c=rings[ring+1][next], d=rings[ring][next];
      if (ring===0) piece([a,b,c]);
      else if (ring===2 && i===0) piece([a,b,c,d],true);
      else if (ring===3 && i===0) {
        piece([a,b,fork]);
        piece([a,fork,d]);
        piece([d,fork,c]);
      } else if (ring===rings.length-2) {
        // Preserva a curvatura dos cacos junto ao aro.
        const arc=[];
        const start=Math.atan2(b[1],b[0]);
        let end=Math.atan2(c[1],c[0]);
        if (end<start) end+=2*Math.PI;
        for (let t=start+.07;t<end;t+=.07) arc.push([paneRadius*Math.cos(t),paneRadius*Math.sin(t)]);
        if (i===0) {
          const top=Math.floor(arc.length*.32), bottom=Math.floor(arc.length*.7);
          piece([a,b,...arc.slice(0,top+1),fork]);
          piece([fork,...arc.slice(top,bottom+1)]);
          piece([fork,...arc.slice(bottom),c,d]);
        } else piece([a,b,...arc,c,d]);
      } else if (random()<.45) {
        piece([a,b,d]);
        piece([d,b,c]);
      } else piece([a,b,c,d]);
    });
  }
  pieces.sort((a,b) => b.duration-a.duration || a.tint-b.tint);
  const cracks = new Path2D();
  for (const shard of pieces) {
    shard.path=loop(shard.points);
    cracks.addPath(shard.path);
  }
  return {origin, pieces, cracks};
}

function crackGlass(mesh, amount, light) {
  const [x,y] = mesh.origin;
  lens.save();
  lens.beginPath();
  lens.arc(0,0,paneRadius,0,Math.PI*2);
  lens.clip();
  lens.beginPath();
  lens.arc(x,y,(paneRadius+Math.hypot(x,y))*amount,0,Math.PI*2);
  lens.clip();
  lens.lineJoin='round';
  lens.strokeStyle='#031226';
  lens.lineWidth=3.5;
  lens.stroke(mesh.cracks);
  for (const shard of mesh.pieces) {
    lens.fillStyle=shard.tint>.5 ? '#b3f6ff18' : '#010c2623';
    lens.fill(shard.path);
    lens.save();
    lens.translate(1.3,-1.1);
    lens.lineWidth=shard.tint*1.7+.45;
    lens.strokeStyle=shard.tint<.28?'#93d9fc9c':'#e3ffff';
    lens.stroke(shard.path);
    lens.restore();
  }
  if (light>0) {
    // Os traços largos dão o halo. O núcleo da fissura fica branco por último.
    lens.globalCompositeOperation='lighter';
    lens.globalAlpha=light;
    for (const [width,color] of [[33,'#035eff29'],[14,'#0bbdff54'],[6,'#4beaffb0'],[2.6,'#ffffff']]) {
      lens.lineWidth=width*(.35+.65*light);
      lens.strokeStyle=color;
      lens.stroke(mesh.cracks);
    }
    const flare=lens.createRadialGradient(x,y,0,x,y,160*light);
    flare.addColorStop(0,'#fff');
    flare.addColorStop(.33,'#79e8ffb0');
    flare.addColorStop(1,'#139bff00');
    lens.fillStyle=flare;
    lens.fillRect(-paneRadius,-paneRadius,2*paneRadius,2*paneRadius);
    lens.globalAlpha=1;
  }
  star(lens,x,y,9 + 44*(1-amount) + 78*light**3);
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
  // O caco principal mostra o verso e volta de frente antes de cruzar a lente.
  // O giro no plano da tela continua durante a passagem.
  const flip=2*Math.PI*(1-(1-approach)**1.45);
  const pitch = lead ? flip-.16*approach : shard.pitch*u;
  const yaw = lead ? .86*Math.sin(flip)+.19*approach : shard.yaw*u;
  const spin = lead ? 5.9*approach + 1.12*pass : shard.roll*u;
  const cp=Math.cos(pitch), sp=Math.sin(pitch), cy=Math.cos(yaw), sy=Math.sin(yaw);
  const cs=Math.cos(spin), ss=Math.sin(spin);
  const ax=cs*cy, ay=ss*cy, bx=cs*sp*sy-ss*cp, by=ss*sp*sy+cs*cp;
  const centerX = lead ? x*(1-approach) + 36*Math.sin(approach*Math.PI) + 194*pass : x + shard.vx*u;
  const centerY = lead ? y*(1-approach) - 29*Math.sin(approach*Math.PI) - 63*pass : y + shard.vy*u + 144*u*u;
  const depth = lead ? 1-.95*approach : 1-u;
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
  // A aresta fica mais evidente quando a face se vira de perfil.
  const tilt = Math.sqrt(Math.max(0,1-(cp*cy)**2));
  lens.strokeStyle='#06152b';
  lens.lineWidth=4+2*approach+tilt*6;
  lens.stroke(face);
  if (tilt>.4) {
    lens.strokeStyle='#419bc6';
    lens.lineWidth=tilt*6;
    lens.stroke(face);
  }
  lens.save();
  lens.clip(face);
  lens.fillStyle='#194767';
  lens.fill(face);
  const scale = 1/depth;
  lens.save();
  lens.translate(centerX*scale, centerY*scale);
  lens.transform(ax*scale,ay*scale,bx*scale,by*scale,0,0);
  lens.drawImage(texture,-paneRadius-x,-paneRadius-y,paneRadius*2,paneRadius*2);
  lens.restore();
  const reflection = Math.abs(Math.sin(yaw*1.8+pitch+.1));
  lens.globalAlpha = lead ? Math.max(.94*approach**3,.11+reflection*.7) : .08+reflection*.78;
  const offset = lead ? 480*approach-1030*pass : centerX*scale-140;
  const angle = lead ? spin+.95 : .55;
  const gx = 520*Math.cos(angle), gy = 520*Math.sin(angle);
  const glaze=lens.createLinearGradient(offset-gx,-gy,offset+gx,gy);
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

// A abertura entre os cacos revela a luz da ruptura. As linhas de velocidade
// partem da mesma origem e atravessam o aro conforme a explosão se expande.
function shockwave(mesh, elapsed) {
  const fade=progress(elapsed,0,250);
  lens.save();
  lens.translate(...mesh.origin);
  const wave=lens.createRadialGradient(0,0,0,0,0,175+fade*950);
  wave.addColorStop(0,'#08142c');
  wave.addColorStop(.63,'#050d23');
  wave.addColorStop(.93,'#213e61');
  wave.addColorStop(1,'#275b8200');
  lens.fillStyle=wave;
  lens.fillRect(-1200,-600,2400,1200);
  if (fade<1) {
    const flash=lens.createRadialGradient(0,0,0,0,0,415+fade*420);
    flash.addColorStop(0,'#fff');
    flash.addColorStop(.35,'#c7ffff');
    flash.addColorStop(.7,'#28c6ff9c');
    flash.addColorStop(1,'#159eff00');
    lens.globalAlpha=(1-fade)**1.6;
    lens.fillStyle=flash;
    lens.fillRect(-1200,-600,2400,1200);
    lens.globalAlpha=1;
  }
  for (let i=0;i<80;i++) {
    lens.rotate(2.4);
    const start=24+((i*31+elapsed*.87)%420);
    const end=370+elapsed*3.8;
    lens.fillStyle=fade<.5?'#eaffff96':i%5===0?'#52c7fc96':'#27588b6e';
    lens.fill(loop([[start,0],[end,-(i%9+1)*3],[end,2]]));
    const d=elapsed*(.8+(i%17)*.13);
    if (d<820) {
      lens.fillStyle=i%3===0?'#ffffff':'#8bdeff';
      lens.fill(loop([[d,0],[d+4,-2-i%4],[d+15+i%22,1]]));
    }
  }
  lens.restore();
}

function scatter(mesh,elapsed,texture) {
  lens.save();
  const recoil=1-progress(elapsed,0,145);
  lens.translate(14*Math.sin(elapsed*.112)*recoil, 9*Math.sin(elapsed*.153)*recoil);
  if (elapsed<=crossing) shockwave(mesh,elapsed);
  for (const piece of mesh.pieces) if (!piece.lead) fly(piece,elapsed,texture);
  fly(mesh.pieces.find(piece=>piece.lead),elapsed,texture);
  // O clarão nas fissuras continua por alguns quadros sobre as peças em movimento.
  if (elapsed<100) {
    const strength=1-elapsed/100;
    lens.translate(...mesh.origin);
    lens.globalCompositeOperation='lighter';
    lens.globalAlpha=strength**2;
    const flash=lens.createRadialGradient(0,0,0,0,0,285+elapsed*3);
    flash.addColorStop(0,'#fff');
    flash.addColorStop(.38,'#7eefffcc');
    flash.addColorStop(1,'#45cbff00');
    lens.fillStyle=flash;
    lens.fillRect(-600,-600,1200,1200);
    star(lens,0,0,130+elapsed*1.8);
  }
  lens.restore();
}

function approachMirror(elapsed, wheels, assembly, mesh) {
  const exit=progress(elapsed,145,575);
  if (exit<1) {
    // O giro vertical é independente do deslocamento lateral do conjunto.
    const turn=elapsed/510;
    draw(position+5*turn+10*turn**2);
    const shift=705*exit**1.55;
    for (const wheel of wheels) wheel.style.transform='translateX('+shift+'px)';
  } else {
    for (const wheel of wheels) wheel.style.display='none';
  }
  const zoom=smooth(progress(elapsed,240,1030));
  const scale=1.12+(magnification-1.12)*zoom;
  const shake=progress(elapsed,575,805);
  const amplitude=Math.sin(shake*Math.PI);
  const dx=11*amplitude*Math.sin(shake*8*Math.PI);
  const dy=6*amplitude*Math.sin(shake*11*Math.PI);
  // O pivô da montagem fica 25 unidades à direita do centro do vidro.
  const centerX = 25*scale*(zoom-1)+dx;
  const offset = (centerX+25*scale-25)/12.8;
  assembly.style.transform='translate('+offset+'%,'+((dy-55)/7.2)+'%) scale('+scale+')';
  if (elapsed>=crackStart) {
    const amount=progress(elapsed,crackStart,925);
    const light=progress(elapsed,885,impact);
    // A malha usa o tamanho final do vidro. Enquanto a câmera se aproxima,
    // as fissuras precisam acompanhar a escala e a vibração do espelho.
    lens.save();
    lens.translate(centerX,dy);
    lens.scale(scale/magnification,scale/magnification);
    crackGlass(mesh,1-(1-amount)**2,light**1.65);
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
  const cut=impact+crossing;
  let texture, switched=false;
  let elapsed=0, last=performance.now();
  // Limita o salto de tempo após uma aba em segundo plano e garante
  // um quadro com a lente coberta mesmo em aparelhos mais lentos.
  while (elapsed<impact+750) {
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
      assembly.classList.add('broken');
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
