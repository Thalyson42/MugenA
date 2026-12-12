// Primitivas de desenho em coordenadas do motif (1280 × 720).
const ink = '#080e20', ice = '#dfffff';
const gold = '#ffbf32', blue = '#43dfff';
const colors = [gold, blue];
const ctx = document.querySelector('#screen').getContext('2d');
const fx = document.querySelector('#shine').getContext('2d');
const resolution = Math.min(2, Math.max(1.25, window.devicePixelRatio * innerWidth / 1280));
for (const c of [ctx, fx]) {
  c.canvas.width = Math.round(1280 * resolution);
  c.canvas.height = Math.round(720 * resolution);
  c.scale(c.canvas.width/1280, c.canvas.height/720);
  c.lineJoin = 'round';
  c.imageSmoothingQuality = 'high';
}
function loop(points) {
  const path = new Path2D();
  for(const [x,y] of points) path.lineTo(x,y);
  path.closePath();
  return path;
}
function paint(path, fill, stroke, weight = 1) {
  if (fill) { ctx.fillStyle = fill; ctx.fill(path); }
  if (stroke) { ctx.lineWidth = weight; ctx.strokeStyle = stroke; ctx.stroke(path); }
}
function poly(points, ...style) { paint(loop(points), ...style); }
function circle(x,y,r,...style) {
  const path = new Path2D();
  path.arc(x,y,r,0,Math.PI*2);
  paint(path,...style);
  return path;
}
function gradient(x,y,X,Y,...stops) {
  const grad = ctx.createLinearGradient(x,y,X,Y);
  for(const [i,col] of stops.entries()){
    if(Array.isArray(col)) grad.addColorStop(...col);
    else grad.addColorStop(i/(stops.length-1),col);
  }
  return grad;
}
function withClip(path,draw) {
  ctx.save();
  ctx.clip(path);
  draw();
  ctx.restore();
}
function dots(path,x,y,w,h,step,col) {
  withClip(path, () => {
    for(let row=0;row*step<h;row++) for(let colNo=0;colNo*step<w;colNo++)
      circle(x+(colNo+(row%2)*.5)*step,y+row*step,step*.24,col);
  });
}
function star(c,x,y,r,angle=-.22) {
  c.save(); c.translate(x,y); c.rotate(angle);
  c.fillStyle = '#f4ffff';
  c.fill(loop([[-r,0],[-.13*r,-.12*r],[0,-1.45*r],[r*.11,-r*.13],[r,0],[r*.1,r*.1],[0,1.45*r],[-r*.11,r*.12]]));
  c.restore();
}
// Os mesmos contornos do menu, com novos glifos, facetas e cortes de reflexo.
const forms = {...letterShapes,
  J:'M1 0H7V8L5 10H0V7.6H4L4.5 7V2.3H.4Z',
  K:'M0 0H2.5V3.9L5 0H8L4.7 4.8 8 10H5L2.5 6V10H0Z',
  Q:'M1.7 0H5.3L7 1.8V7.6L8.4 10.4H5.7L5.4 10H1.7L0 8.2V1.8ZM3 2.3L2.5 3V7L3 7.7H4.5V3L4 2.3Z',
  Y:'M0 0H2.8L4 3.5 5.6 0H8.5L5.1 6.3V10H2.5V6Z',
  Z:'M.6 0H7.7V2L3.1 7.8H7.3L6.8 10H-.4V7.9L4 2.3H0Z',
  1:'M.6 1.4L3 0H5V10H2.3V3L0 4Z',
  2:'M0 0H5.5L7 1.5V4.4L3 7.7H7L6.5 10H0V6.5L4.4 3V2.3H0Z',
  3:'M0 0H5.6L7 1.6V4L5.7 5L7 6V8.5L5.5 10H0V7.8H4L4.5 7.4V6.2H1L1.5 4H4.5V2.7L4 2.2H0Z',
  4:'M2 0H4.6L2.6 5.5H4.8V2H7.2V5.5H8V7.6H7.2V10H4.8V7.6H0V5.3Z'
};
const glyphs = Object.fromEntries(Object.entries(forms).map(([key,value])=>[key,new Path2D(value)]));
const widths = {...letterWidths,Y:8,K:8,1:5};
function type(text,x,y,h,fill='silver',max=900,angle=0) {
  const word = new Path2D();
  let w = 0;
  for(const letter of text){
    if(letter===' ') { w+=3.6; continue; }
    word.addPath(glyphs[letter],new DOMMatrix().translate(w,0));
    w+=(widths[letter] || 7)+1;
  }
  ctx.save();
  ctx.translate(x,y);ctx.rotate(angle);
  ctx.scale(Math.min(h*.094,max/w),h/10);
  ctx.transform(1,0,-.23,1,0,0);
  ctx.translate(-w/2,-5);
  const silver = fill==='silver';
  const material = silver ?
    gradient(0,0,1,10,'#efffff',[.38,'#fff'],[.43,'#a6d9e8'],[.74,'#d6f6ff'],'#fff') :
    gradient(0,0,1,10,fill===gold?'#fff3a9':'#c5fcff',[.43,fill],[.48,fill===gold?'#ff9621':'#00a0f4'],fill);
  ctx.save();ctx.translate(.44,.83);
  paint(word,ink,ink,1.75);
  paint(word,silver?'#255084':fill===gold?'#e54220':'#1548bf');ctx.restore();
  paint(word,null,ink,1.05);
  ctx.fillStyle=material;ctx.fill(word,'evenodd');
  ctx.clip(word,'evenodd');
  for (let i=4;i<w;i+=17) {
    poly([[i,0],[i+3,0],[i-2,10],[i-4,10]],'#ffffff50');
    poly([[i+4.1,0],[i+4.5,0],[i-.5,10]],'#ffffffc9');
  }
  ctx.restore();
}
let sparkles=[], panes=[];
function glass(points, box, image, {color,depth=5,glint=0,grid=false}={}) {
  const [x,y,w,h]=box;
  const path = loop(points);
  ctx.save();ctx.translate(0,depth+2);paint(path,'#030b1add',ink,4);ctx.restore();
  paint(path,ink,ink,color?13:5);
  if(color) paint(path,null,color,9);
  withClip(path,()=>{
    ctx.fillStyle='#0d263f';ctx.fillRect(x,y,w,h);
    image();
    // Refração no bordo inferior, película azul e dois reflexos de janela.
    paint(path,gradient(x,y,x+w*.35,y+h,'#8edcff44','#2269a006','#03183c27','#48c4fe55'));
    const stripe = (start,width,alpha) => {
      const l=x+w*start;
      poly([[l,y],[l+w*width,y],[l+w*width-h*.64,y+h],[l-h*.64,y+h]],alpha);
    };
    stripe(.32,.19,'#ebffff30');stripe(.53,.028,'#ffffff90');
    stripe(.59,.011,'#ffffff54');stripe(1,.08,'#b4eaff26');
    if(!grid) {
      poly([[x,y+h],[x+w,y+.71*h],[x+w,y+h]],'#00244e32');
      poly([[x+w*.7,y+h],[x+w,y+.35*h],[x+w,y+h]],'#dcfcff22');
    }
    // Biseau taillé face par face plutôt qu'un filet régulier.
    const inner=points.map(([a,b])=>[a+(x+w/2-a)*depth*2/w,b+(y+h/2-b)*depth*2/h]);
    points.forEach((p,i)=>{
      const j=(i+1)%points.length, q=points[j];
      const isLit=(q[0]-p[0])-(q[1]-p[1])*.6>0;
      poly([p,q,inner[j],inner[i]],isLit?'#ebffff93':'#5391ba85');
      poly([p,q,[(q[0]+inner[j][0])*.5,(q[1]+inner[j][1])*.5]],isLit?'#ffffffae':'#99edff96');
    });
  });
  paint(path,null,color || '#b0edff',grid?1.4:2.3);
  if(glint!==null) {
    const [a,b]=points[glint];
    const [u,v]=points[(glint+1)%points.length];
    const sx=a*.73+u*.27, sy=b*.73+v*.27;
    star(ctx,sx,sy,grid?4:8);
    sparkles.push([sx,sy,grid?7:14]);
  }
  panes.push(path);
}
// Refletor estreito se move sobre as peças, sem alterar as ilustrações.
const reduce = matchMedia('(prefers-reduced-motion: reduce)');
let lastTime=0;
function reflections(ms) {
  requestAnimationFrame(reflections);
  if (ms-lastTime<32) return;
  lastTime=ms;
  fx.clearRect(0,0,1280,720);
  if(reduce.matches) return;
  const x=(ms%6400)*.47-200;
  if(x<1780) {
    const glare=fx.createLinearGradient(x,0,x+95,60);
    for(const [at,col] of [[0,'#ffffff00'],[.6,'#c9faff23'],[.7,'#fff4'],[.72,'#ffffff00'],[.8,'#e5ffff32'],[1,'#ffffff00']])
      glare.addColorStop(at,col);
    fx.fillStyle=glare;
    for(const path of panes) fx.fill(path);
  }
  sparkles.forEach(([x,y,r],i)=>{
    const a=Math.pow(Math.max(0,Math.sin(ms*.0024+i*4.2)),10);
    if(a>.01) star(fx,x,y,r*a,ms*.0004);
  });
}
function backdrop(logo) {
  // Aro e vidro do menu. As fraturas convergem em dois pontos de impacto.
  let seed=7329;
  const rnd=()=> (seed=seed*16807%2147483647)/2147483647;
  const cx=640,cy=345;
  ctx.fillStyle=gradient(0,0,1280,0,'#1c0d3336','#081638bf','#101938bb','#071d4536');
  ctx.fillRect(0,0,1280,720);
  for(let side=0;side<2;side++){
    ctx.save();
    if(side){ ctx.translate(1280,720);ctx.rotate(Math.PI); }
    const corner=loop([[0,0],[368,0],[0,275]]);
    dots(corner,0,0,380,280,7,'#051330ab');
    poly([[0,0],[254,0],[0,225],[75,122],[0,186]],'#08152e');
    poly([[0,0],[149,0],[0,141]],'#de4237');
    poly([[0,28],[34,0],[84,0],[0,85]],'#ffd181');
    poly([[0,158],[222,0],[194,0]],'#234278');
    ctx.restore();
  }
  // Filetes de velocidade e lascas soltas pelo impacto.
  for(let i=0;i<124;i++){
    let angle=rnd()*Math.PI*2, r=270+rnd()*190;
    ctx.save();ctx.translate(cx,cy);ctx.rotate(angle);
    const d=rnd()**2*160+25;
    poly([[r,0],[r+d,rnd()*3],[r+7,1+rnd()*5]], i%2?'#8ccfff24':'#05143491');
    ctx.restore();
  }
  circle(cx,cy,301,ink);
  circle(cx,cy,296,gradient(340,60,965,570,'#cc7b46','#ffe298','#a95b32','#feeaae','#be6231'));
  circle(cx,cy,290,ink,'#ffecaf',3);
  const orb=circle(cx,cy,285,gradient(400,89,817,607,'#2b687c','#163f55','#0e2139'));
  withClip(orb,()=>{
    for (const [x,y] of [[399,285],[877,365],[574,116],[678,548]]) {
      let a=rnd();
      while (a<Math.PI*2) {
        const b=a+.115+rnd()*.62;
        const point=(s,l)=>[x+Math.cos(s)*l,y+Math.sin(s)*l];
        const root=point(a,rnd()*22), joint=point(a,45+rnd()*56);
        const far=point(a-.04,210+rnd()*103);
        const next=point(b,110+rnd()*140);
        const polygon=[root,joint,far,next,point(b,.4*rnd()*125)];
        poly(polygon, [ink+'52','#b1f5ff1b','#77ddff46','#3474a853'][Math.floor(rnd()*4)],'#070e24',2);
        poly([root,joint,far,[joint[0]+2,joint[1]+2]],'#a6e7ffaa');
        poly([root,point(a+.085,53),joint],rnd()<.5?ink:'#abdff577');
        poly([joint,point(b,133),point(b,136)],'#c6f9ff95');
        a=b;
      }
    }
    // Fissuras finas interrompidas, com um filete claro no lado polido.
    for (const [x,y,dir] of [[399,285,1],[877,365,-1]]) {
      ctx.save(); ctx.translate(x,y); ctx.scale(dir,1);
      poly([[-12,-5],[-6,-18],[-2,-9],[22,-28],[13,2],[22,15],[2,14],[-12,36],[-8,9],[-27,6]],'#061226');
      for(const points of [
        [[0,0],[-18,-25],[-14,-37],[-28,-58],[-27,-79],[-43,-104]],
        [[0,0],[15,-47],[12,-61],[36,-87],[23,-92],[62,-162]],
        [[0,0],[-13,30],[-9,40],[-26,64],[-23,76],[-47,89]],
        [[0,0],[9,51],[3,64],[17,98],[11,127],[38,149]],
        [[0,0],[25,23],[33,45],[56,53]], [[0,0],[-24,-11],[-37,-9],[-54,-22]],
        [[-26,64],[-20,96],[-25,103],[-13,151]], [[12,-61],[4,-82],[13,-103]]
      ]){
        const end=points.slice().reverse();
        poly([...points,...end.map(([a,b],i)=>[a+i*.7,b+.4])],ink);
        poly([...points,...end.map(([a,b],i)=>[a+i*.35,b])],'#c4faffb5');
      }
      poly([[-6,-10],[2,-3],[-3,5]],ice);
      poly([[-19,16],[-8,11],[-11,6]],'#a3eeff');
      star(ctx,8,-13,8);
      ctx.restore();
    }
  });
  for(let i=0;i<78;i++){
    const a=rnd()*6.28,r=288+Math.pow(rnd(),1.3)*260;
    const x=cx+Math.cos(a)*r,y=cy+Math.sin(a)*r;
    const l=5+Math.pow(rnd(),2)*45;
    if(y<78 && x>380 && x<914)continue;
    ctx.save();ctx.translate(x,y);ctx.rotate(a+rnd()-.5);
    poly([[0,0],[-l,l*.33],[-l*.74,-l*.13]],gradient(-l,0,0,0,'#366ba2','#bcfbff9c'),ink,2.4);
    poly([[0,0],[-l,l*.33],[-l*.66,l*.12]],'#e2ffffde');
    poly([[-l,l*.33],[-l*.74,-l*.13],[-l*.56,l*.1]],'#126697b0');
    if(i%8===0)star(ctx,0,0,l*.17);
    ctx.restore();
  }
  ctx.drawImage(logo,16,10,235,72);
}
