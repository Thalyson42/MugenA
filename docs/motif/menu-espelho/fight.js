// Prévia do HUD em coordenadas de 1280 × 720. O cenário e as poses ficam
// em outra camada, sem precisar redesenhar a luta a cada reflexo.
const field=document.querySelector('#field');
field.width=ctx.canvas.width;
field.height=ctx.canvas.height;
const targets=document.querySelector('#targets');
const live=document.querySelector('#live');
const modes=[...document.querySelectorAll('#modes button')];
const demo=document.querySelector('#demo'), pause=document.querySelector('#pause');
const query=new URLSearchParams(location.search);
const lineup=[0,1].map(matchPreview.lineup);
let sizes=[1,1],endTimer;
const entrants=()=>lineup.map((team,i)=>team.slice(0,sizes[i]));
window.addEventListener('pagehide',()=>clearTimeout(endTimer));
function victory(side){
  clearTimeout(endTimer);
  const lead=fighters.find(f=>f.side===side&&f.hp>0)?.slot||0;
  location.href=matchPreview.route('victory',entrants(),arena,{winner:side+1,lead,match:query.get('match')||1});
}
function result(){
  clearTimeout(endTimer);
  const left=fighters.some(f=>!f.side&&f.hp), right=fighters.some(f=>f.side&&f.hp);
  const winner=left!==right?+right:null;
  document.querySelector('#result').textContent=winner===null?'Vitória':'Vitória P'+(winner+1);
  if(winner!==null&&query.has('match'))endTimer=setTimeout(()=>victory(winner),1100);
}
const clamp=(x,max=1)=>Math.min(max,Math.max(0,x));
const tau=2*Math.PI;
let count=1, arena=1, fighters=[], now=0, last=0, seconds=99;
let paused=false, playing=false, nextHit=0, dirty=true, fieldDirty=true;
let pieces=[];
const stageCuts=[[3,298],[315,574],[628,918],[941,1206]];
const positions=[
  [],[[387,593,359]],[[473,589,315],[221,551,256]],
  [[504,606,277],[316,591,220],[128,613,225]],
  [[526,616,235],[368,538,207],[254,627,221],[102,567,194]]
];
// Os cenários da seleção são panoramas. O piso prolonga o palco até o
// primeiro plano com os mesmos pontos de fuga para as duas equipes.
function platform(){
  const sunset=arena===0;
  const [base,lit,seam]=sunset ? ['#562b43','#ed9665','#260f25'] :
    arena===2 ? ['#476660','#b8dba1','#163644'] : ['#9794ad','#fff2c6','#423853'];
  ctx.fillStyle=gradient(0,500,0,720,lit,base);
  ctx.fillRect(0,500,1280,220);
  let seed=762;
  const rand=()=> (seed=seed*16807%2147483647)/2147483647;
  const proj=(u,y)=>[640+u*(1+(y-500)*.007),y];
  let y=500;
  while(y<720) {
    const next=y+(sunset?13:18)*(1+(y-500)*.012);
    for(let u=-910+rand()*130;u<700;){
      const v=u+100+rand()*(sunset?240:89);
      const a=proj(u,y),b=proj(v,y),c=proj(v,next),d=proj(u,next);
      poly([a,b,c,d],rand()>.5?base+'58':lit+'1e',seam,2);
      poly([a,b,[b[0]-6,y+1],[a[0]+6,y+3]],lit+'ad');
      for(let i=0;i<14;i++){
        const l=u+rand()*(v-u)*.7, h=y+rand()*(next-y);
        const end=l+rand()*(v-l)*(sunset?.94:.48);
        poly([proj(l,h),proj(end,h),proj(l+2,h+rand()*2.5)],rand()>.5?lit+'52':seam+'46');
      }
      u=v;
    }
    y=next;
  }
  ctx.fillStyle=gradient(0,0,1280,0,seam+'b0',lit+'2a',seam+'b0');
  ctx.fillRect(0,500,1280,220);
  if(sunset)for(let i=0;i<36;i++){
    const x=rand()*1280,y=500+rand()*220;
    poly([[x-8,y],[x-3,y-1],[x-5,y-4],[x+3,y-2],[x+9,y-3],[x+3,y+2]],i%2?'#ff6340':'#ce2931',seam,1);
  }
}
function drawStage() {
  const [top,floor]=stageCuts[arena];
  const cut=arena===1?100:169, start=arena===1?72:0;
  const back=art.arenas, span=1254-2*cut;
  if(start){
    ctx.drawImage(back,cut,top,span,1,0,0,1280,start+1);
    ctx.fillStyle=gradient(0,0,0,start,'#08132c','#0e1c3800');
    ctx.fillRect(0,0,1280,start);
  }
  ctx.drawImage(back,cut,top,span,floor-top,0,start,1280,500-start);
  if(arena===1)ctx.drawImage(back,cut,floor,span,48,0,500,1280,220);
  else platform();
  ctx.fillStyle=gradient(0,0,0,720,'#051530ed',[.22,'#0c133659'],[.48,'#0b19462b'],[.7,'#07153f36'],'#030e28bb');
  ctx.fillRect(0,0,1280,720);
  if(count>2){
    ctx.fillStyle=gradient(0,0,1280,0,'#030e29b0',[.25,'#06193600'],[.75,'#06193600'],'#030e29b0');
    ctx.fillRect(0,0,1280,720);
  }
  for(const f of [...fighters].sort((a,b)=>positions[a.members][a.slot][1]-positions[b.members][b.slot][1])){
    if(!f.hp)continue;
    const [left,y,w]=positions[f.members][f.slot], x=f.side?1280-left:left;
    const bottom=y-(f.id===3?32:0);
    const pose=()=>atlas(f.id,x-w/2,bottom-w,w,w,!!f.side,true);
    if(arena===1){
      ctx.save();ctx.globalAlpha=.23;
      ctx.translate(0,y*1.54);ctx.scale(1,-.54);pose();ctx.restore();
    }
    ctx.save();ctx.translate(x,y-6);ctx.scale(1,.16);
    const shadow=ctx.createRadialGradient(0,0,0,0,0,w*.6);
    shadow.addColorStop(0,'#000117fc');shadow.addColorStop(.68,'#03061dc9');shadow.addColorStop(1,'#04092100');
    circle(0,0,w*.6,shadow);
    ctx.restore();
    pose();
  }
  const bg=field.getContext('2d');
  bg.drawImage(ctx.canvas,0,0);
  ctx.clearRect(0,0,1280,720);
  fieldDirty=false;
}

// A metade direita é espelhada, exceto os textos e os dígitos.
function label(f,word,x,y,h,tint='silver',max=240,angle=0) {
  ctx.save();ctx.translate(x,y);
  if(f.side)ctx.scale(-1,1);
  type(word,0,0,h,tint,max,f.side?-angle:angle);
  ctx.restore();
}
function highlight(path,x,y,r=6) {
  const m=ctx.getTransform(), p=new Path2D();
  const matrix=new DOMMatrix().scale(1280/ctx.canvas.width,720/ctx.canvas.height).multiply(m);
  p.addPath(path,matrix);
  panes.push(p);
  const pt=new DOMPoint(x,y).matrixTransform(matrix);
  sparkles.push([pt.x,pt.y,r]);
  star(ctx,x,y,r*.62);
}
function stroke(c,pts,col,width) {
  c.beginPath();
  for(const [x,y] of pts)c.lineTo(x,y);
  c.strokeStyle=col;c.lineWidth=width;c.stroke();
}
function prism(path,x,y,w,h) {
  withClip(path,()=>{
    ctx.fillStyle=gradient(0,y,0,y+h,'#ffffff94',[.42,'#ffffff14'],[.46,'#0c215723'],[.88,'#14347944'],'#abeaff72');
    ctx.fillRect(x,y,w,h);
    for(const [start,size,alpha] of [[.03,.17,.14],[.22,.017,.38],[.52,.08,.14],[.78,.12,.21],[.914,.009,.56]]){
      const a=x+w*start, b=a+w*size;
      poly([[a,y],[b,y],[b-h*.72,y+h],[a-h*.72,y+h]],'rgba(245,255,255,'+alpha+')');
    }
    poly([[x,y+h],[x+w,y+h*.7],[x+w,y+h]],'#f0ffff30');
  });
}
function hpColors(hp) {
  if(hp<=25) return ['#ffdbaa','#ff6244','#ff2044','#b4073e','#ff7273'];
  if(hp<=50) return ['#fffcdc','#ffe852','#ffae16','#e3670c','#ffcf34'];
  return ['#edffbc','#aafa42','#4ae649','#09a957','#7aff9b'];
}
// O mesmo espaço de coordenadas acompanha a superfície reta ou circular.
// A posição dos impactos é estável; o dano só prolonga e acrescenta trincas.
function fractures(f,skin) {
  const {point,len,h,path}=skin;
  const damage=1-f.hp/100;
  if(!damage||!f.hp)return;
  withClip(path,()=>{
    const strikes=[.82,.43,.65,.25,.94,.55,.1,.73,.34,.19];
    let previous;
    for(let i=0;i<strikes.length;i++){
      const growth=clamp((damage*strikes.length-i)*.75);
      if(!growth)break;
      let seed=461+i*947+f.id*5021;
      const random=()=>(seed=seed*16807%2147483647)/2147483647;
      const u=len*strikes[i],v=h*(.25+random()*.5);
      const start=point(u,v);
      if(previous && damage>.38 && i>1 && Math.abs(previous.u-u)<len*.33) {
        const mid=point((u+previous.u)/2,h*(i%2?.2:.75));
        const bridge=[previous.start,mid,start];
        poly([...bridge,point(u,h)],i%2?'#a6eaff33':'#031b4966');
        stroke(ctx,bridge,ink,1.8);
        stroke(ctx,bridge.map(([x,y])=>[x,y-.7]),'#c9f6ff',.8);
      }
      previous={u,start};
      for(let j=0;j<6;j++) {
        const a=(j+random()*.68)*tau/6;
        const dx=Math.cos(a)*len*(.038+random()*.092)*growth;
        const dy=Math.sin(a)*h*(.75+random()*.57)*growth;
        const p=point(u+dx*.43,v+dy*.33);
        const bend=point(u+dx*.59,v+dy*.46+h*(random()-.5)*.48*growth);
        const end=point(u+dx,v+dy);
        const line=[start,p,bend,end], width=h<20?1.55:2.55;
        stroke(ctx,line,'#071327e8',width);
        stroke(ctx,line.map(([x,y])=>[x+.5,y-.55]),'#eeffffde',width*.39);
        if(j%2===0)poly([p,bend,point(u+dx*.64,v+dy*.28)],'#bef9ff66');
      }
      star(ctx,...start,Math.min(4,h*.12)*growth);
    }
  });
}
// O vidro da vida se solta da moldura quando o valor cruza zero.
// Energia, retrato e relógio não participam da simulação de estilhaços.
function shatter(f) {
  const {point,len,h}=f.skin;
  const slices=Math.ceil(len/17);
  const world=([x,y])=>[f.side?1280-x:x,y];
  for(let i=0;i<slices;i++){
    const a=i*len/slices,b=(i+1)*len/slices;
    const row=[point(a,0),point(b,0),point(b,h),point(a,h)].map(world);
    for(const tri of [[row[0],row[1],row[2]],[row[2],row[3],row[0]]]){
      const x=tri.reduce((s,p)=>s+p[0],0)/3,y=tri.reduce((s,p)=>s+p[1],0)/3;
      const rand=Math.random;
      pieces.push({owner:f,x,y,points:tri.map(([u,v])=>[u-x,v-y]),born:now,
        vx:rand()*300-150,vy:-60+rand()*280,spin:rand()*16-8,flip:rand()*12+3,life:.5+rand()*.39});
    }
  }
}
function debris(){
  pieces=pieces.filter(p=>now-p.born<p.life*1000);
  for(const p of pieces){
    const t=(now-p.born)/1000;
    fx.save();fx.translate(p.x+p.vx*t,p.y+p.vy*t+440*t*t);
    fx.globalAlpha=clamp((p.life-t)*3.8);
    fx.rotate(t*p.spin);fx.scale(Math.cos(t*p.flip),1+t*.4);
    fx.fillStyle=Math.sin(p.flip*t)>.4?'#f5feffdc':'#70c7f1cc';
    const tri=loop(p.points);
    fx.fill(tri);fx.lineWidth=1.4;fx.strokeStyle='#142b52';fx.stroke(tri);
    stroke(fx,p.points.slice(0,2),'white',2);
    fx.restore();
  }
}

function blade(x,y,w,h) {
  return loop([[x+h*.31,y],[x+w,y],[x+w-h*.55,y+h],[x,y+h]]);
}
function health(f,x,y,w,h){
  const path=blade(x,y,w,h);
  const skin=f.skin={path,len:w,h,point:(u,v)=>[x+u,y+v]};
  paint(path,'#100f27',ink,11);
  paint(path,null,'#93bed7',4);
  paint(path,null,ink,1.4);
  if(!f.hp)return;
  withClip(path,()=>{
    ctx.fillStyle=gradient(x,y,x,y+h,'#46122e','#1b132d','#2b1833');ctx.fillRect(x,y,w,h);
    const extent=value=>16+(w-16)*value/100;
    ctx.fillStyle='#ee4046';ctx.fillRect(x,y,extent(f.trail),h);
    ctx.fillStyle=gradient(x,y,x,y+h,...hpColors(f.hp));ctx.fillRect(x,y,extent(f.hp),h);
    if(f.hp<100) {ctx.fillStyle=ice;ctx.fillRect(x+extent(f.hp)-2,y,2,h);}
    for(let i=1;i<10;i++){
      const pos=x+w*i/10;
      poly([[pos-2,y+h],[pos+2,y+h],[pos+3,y+h*.76]],'#05112594');
    }
  });
  prism(path,x,y,w,h);
  fractures(f,skin);
  highlight(path,x+w*.26,y,8);
}
function power(f,x,y,w,h,big=false){
  const path=blade(x,y,w,h);
  paint(path,'#091630',ink,big?13:8);
  paint(path,null,big?'#73acdc':'#7b9ec1',big?5:3);
  paint(path,null,ink,1);
  withClip(path,()=>{
    ctx.fillStyle=gradient(x,y,x,y+h,'#b8fdff','#3ad5ff','#0097ff','#3749da','#829fff');
    ctx.fillRect(x,y,w*f.power/300,h);
    for(let i=1;i<=2;i++){
      const u=x+w*i/3;
      stroke(ctx,[[u+h*.18,y],[u-h*.18,y+h]],ink,big?4:2);
    }
  });
  prism(path,x,y,w,h);
  highlight(path,x+w*.81,y,5);
  if(big) {
    const color=colors[f.side];
    poly([[x-38,y-27],[x+117,y-27],[x+97,y-4],[x-24,y+4]],ink);
    typePower(f,x+50,y-17,18);
    poly([[x-50,y-21],[x+8,y-12],[x-6,y+h+9],[x-76,y+h+12]],ink,color,3);
    label(f,String(Math.floor(f.power/100)),x-32,y+5,44,color);
    for(let i=0;i<3;i++){
      const u=x+w-13+i*11;
      poly([[u,y+h],[u+14,y],[u+21,y],[u+7,y+h]],color,ink,2);
    }
  }
}
function typePower(f,x,y,h) {
  label(f,f.power===300?'MAX':'POWER',x,y,h,f.power===300?gold:'silver');
}

function portrait(f,x,y,w,h,round=false){
  const border=colors[f.side];
  let path;
  if(round){
    path=circle(x+w/2,y+h/2,w/2,ink,ink,6);
  }else{
    path=loop([[x,y+h*.17],[x+w*.33,y],[x+w,y+h*.05],[x+w*.86,y+h*.84],[x+w*.15,y+h],[x+w*.04,y+h*.72]]);
    paint(path,ink,ink,11);
    paint(path,null,border,6);
  }
  withClip(path,()=>{
    if(!f.hp)ctx.filter='grayscale(1)';
    atlas(f.id,x,y-(w-h)*.5,w,w);
    glassFilm(ctx,x,y,w,h);
    if(!f.hp){ctx.fillStyle='#00000050';ctx.fillRect(x,y,w,h);}
  });
  paint(path,null,round?'#d6f7ff':border,2);
  if(f.hp)highlight(path,x+w*.36,y+h*.01,8);
  if(!f.hp)label(f,'KO',x+w/2,y+h*.6,w*.31,gold,w*.72,-.11);
}
function railHud(f,extra=0){
  const solo=(f.members??count)===1, y=solo?52:42+f.slot*101;
  const x=solo?127:98, w=574+extra-x, h=solo?25:19;
  const color=colors[f.side];
  // É a mesma lâmina, com um rebaixo para a energia nas duplas.
  poly([[14,y-7],[x-10,y-23],[x+210,y-20],[x+240,y-10],
    [x+w+16,y-10],[x+w-13,y+h+8],[x+60,y+h+9],[x-38,y+h+29]],ink,ink,5);
  poly([[x,y-9],[x+w+13,y-9],[x+w-9,y+h+6],[x+w-28,y+h+6],
    [x+w-14,y-5],[x,y-3]],color);
  poly([[x+210,y-11],[x+235,y-18],[x+w+17,y-12]],color);
  for(let n=0;n<4;n++){
    const px=x+240+n*14;
    poly([[px,y-11],[px+6,y-19],[px+15,y-19],[px+9,y-11]],n===0?ice:color);
  }
  health(f,x,y,w,h);
  const pw=solo?125:92,ph=solo?116:83,py=solo?16:y-30;
  if(solo){
    poly([[23,674],[98,652],[464,654],[436,703],[10,711]],ink);
    poly([[18,706],[397,694],[457,695],[420,702]],color);
    power(f,98,661,337,27,true);
  }else{
    power(f,x+5,y+38,244,13);
    label(f,String(Math.floor(f.power/100)),x+265,y+44,23,color);
    typePower(f,x+312,y+44,12);
  }
  portrait(f,18,py,pw,ph);
  const name=names[f.id];
  const nameW=Math.min(178,name.length*(solo?21:16));
  label(f,'P'+(f.side+1),x+(solo?42:33),y-(solo?23:16),solo?20:15,color,41,-.04);
  label(f,name,x+(solo?73:57)+nameW/2,y-(solo?25:18),solo?27:21,'silver',nameW,-.025);
}
// Os identificadores seguem os slots da engine. Cada time parte da borda.
function playerId(f){return 'P'+(1+f.side+2*f.slot);}
function compactLayout(slot,members=count){
  const triple=members===3;
  const x=triple?96+185*slot:72+136*slot;
  const w=triple?151:127;
  return {x,y:81,r:triple?55:53,w,px:x-Math.floor(w/2),py:141};
}
// Power fills the missing sector from the left end of the life ring.
function powerArc(x,y,r,ratio){
  const start=tau*.37, end=start-tau*.225*ratio;
  const path=new Path2D();
  path.arc(x,y,r,start,end,true);
  path.arc(x,y,r-15,end,start);
  path.closePath();
  return path;
}
function ringCharge(x,y,r,ratio){
  const fill=ctx.createRadialGradient(x,y,r-15,x,y,r);
  ['#fbffff','#83eeff','#198af1','#14449e','#98eeff'].forEach((c,i)=>fill.addColorStop(i/4,c));
  const path=powerArc(x,y,r,ratio);
  paint(path,fill);
  withClip(path,()=>glassFilm(ctx,x-r,y,r*2,r,true));
}
function compactHud(f){
  const {x,y,r,w,px,py}=compactLayout(f.slot,f.members);
  const h=15, a=tau*.37, span=tau*.775;
  const mid=r-h*.5, len=mid*span, color=colors[f.side];
  const point=(u,v)=>{
    const angle=a+u/mid;
    return [x+Math.cos(angle)*(r-v),y+Math.sin(angle)*(r-v)];
  };
  function arc(v,ratio=1){
    const p=new Path2D(),end=a+span*ratio;
    p.arc(x,y,r-v,a,end);
    p.arc(x,y,r-h+v,end,a,true);
    p.closePath();return p;
  }
  const path=arc(0);
  f.skin={path,len,h,point};
  // The nameplate meets the bottom of the ring.
  poly([[px-2,py],[x-29,py-5],[x-19,py-20],[x+19,py-20],[x+29,py-5],
    [px+w+2,py],[px+w-12,py+23],[x,py+26],[px+12,py+23]],ink);
  poly([[px+3,py+1],[px+w-3,py+1],[px+w-15,py+21],[x,py+24],[px+15,py+21]],
    gradient(0,py,0,py+24,'#315579','#121d3d','#0d172c'));
  poly([[px+2,py+1],[px+8,py+1],[px+19,py+21],[px+12,py+18]],color);
  poly([[px+w-2,py+1],[px+w-8,py+1],[px+w-19,py+21],[px+w-12,py+18]],color);
  poly([[x-28,py+23],[x+29,py+23],[x,py+26]],color);
  circle(x,y,r-h+1,'#07142b',ink,8);
  paint(path,'#20152c',ink,10);
  paint(path,null,color,4.5);
  paint(path,null,ink,1.8);
  if(f.hp){
    withClip(path,()=>{
      if(f.trail>f.hp)paint(arc(0,f.trail/100),'#ef384b');
      const fill=ctx.createRadialGradient(x,y,r-h,x,y,r);
      hpColors(f.hp).forEach((c,i)=>fill.addColorStop(i/4,c));
      paint(arc(0,f.hp/100),fill);
      glassFilm(ctx,x-r,y-r,r*2,r*2,true);
      for(let i=1;i<8;i++)stroke(ctx,[point(i*len/8,0),point(i*len/8,h*.35)],'#051536bd',1.2);
    });
    fractures(f,f.skin);
    highlight(path,...point(len*.28,0),8);
  }
  const half=r-h-2;
  portrait(f,x-half,y-half,half*2,half*2,true);
  paint(powerArc(x,y,r,1),'#102344',ink,6);
  paint(powerArc(x,y,r,1),null,'#9bdfff',2);
  if(f.power>0)ringCharge(x,y,r,clamp(f.power/300));
  label(f,playerId(f),x,y-r+7,17,color,35);
  label(f,String(Math.floor(f.power/100)),x,128,26,color,33);
  label(f,names[f.id],x,py+11,19,'silver',w-32,-.025);
}
function clockFace(compact=count>2){
  ctx.save();ctx.translate(640,69);
  const warning=seconds<=10;
  for(const dir of [-1,1]){
    ctx.save();ctx.scale(dir,1);
    ctx.save();
    if(compact)ctx.scale(.76,1);
    poly([[16,-6],[63,-17],[116,28],[74,17],[61,33],[31,12]],ink,ink,4);
    poly([[30,11],[63,-8],[104,23],[66,10],[55,28]],gradient(40,0,90,26,'#235089','#a4ddf5','#204484'),ink,3);
    poly([[33,11],[63,-8],[90,12],[49,4]],'#d3faffad');
    poly([[70,22],[101,31],[45,37],[14,27]],ink);
    ctx.restore();
    for(const d of [0,1]){
      const u=compact?60+d*23:69+d*24;
      poly([[u-9,34],[u+1,24],[u+10,32],[u,43]],'#263253',ink,5);
      poly([[u-7,34],[u+1,25],[u+7,32],[u,40]],'#17213d','#89a5bf',1.7);
      poly([[u-6,33],[u+1,26],[u+6,32]],'#d8fbff57');
    }
    ctx.restore();
  }
  circle(0,0,57,ink,ink,6);
  circle(0,0,54,gradient(-15,-45,40,43,'#fff9c6','#cb7833','#ffda70','#934725'));
  const pane=circle(0,0,48,gradient(0,-45,0,45,'#245b80','#0d1b38','#0a1428'),ink,4);
  withClip(pane,()=>glassFilm(ctx,-48,-48,96,96));
  for(let i=0;i<32;i++){
    ctx.rotate(tau/32);
    poly([[-1,-45],[1,-45],[1,i%4?-42:-38],[-1,i%4?-42:-38]],i%4?'#7093b2':'#ffe19b');
  }
  type('TIME',0,-29,10,gold,41);
  type(String(seconds).padStart(2,'0'),1,4,42,warning?gold:'silver',71);
  star(ctx,-39,-35,8);
  ctx.restore();
}
function renderHud(){
  if(fieldDirty)drawStage();
  ctx.clearRect(0,0,1280,720);
  panes=[];sparkles=[];
  for(const f of fighters){
    ctx.save();
    if(f.side){ctx.translate(1280,0);ctx.scale(-1,1);}
    if(f.members>2)compactHud(f);else railHud(f);
    ctx.restore();
  }
  clockFace();dirty=false;
}

function announce(f) {
  const info=(f.members>2?playerId(f):'P'+(f.side+1))+' · '+names[f.id]+' · Vida '+f.hp+'% · Energia '+f.power+'/300';
  live.textContent=info;
  f.damageButton.setAttribute('aria-label',info+(f.hp?' · Aplicar dano':' · Restaurar vida'));
  f.powerButton.setAttribute('aria-label',info+' · Alterar energia');
}
function damage(f,amount=20) {
  if(!f.hp){
    f.hp=f.trail=100;
    pieces=pieces.filter(p=>p.owner!==f);
    fieldDirty=true;
  }else{
    f.hp=Math.max(0,f.hp-amount);
    f.hitTime=now;
    if(!f.hp){
      if(!reduce.matches&&!paused)shatter(f);
      fieldDirty=true;
    }
    if(reduce.matches||paused)f.trail=f.hp;
  }
  dirty=true;announce(f);result();
}
function charge(f){
  f.power=f.power===300?0:Math.min(300,f.power+50);
  dirty=true;announce(f);
}
function hitArea(f,x,y,w,h,action) {
  const el=document.createElement('button');
  Object.assign(el.style,{left:(f.side?1280-x-w:x)/12.8+'%',top:y/7.2+'%',width:w/12.8+'%',height:h/7.2+'%'});
  el.onclick=()=>{stopDemo();action(f);};
  targets.append(el);
  return el;
}
function bindFighter(f){
  const i=f.slot;
  if(f.members===1){
    f.damageButton=hitArea(f,12,6,563,132,damage);
    f.powerButton=hitArea(f,12,620,460,96,charge);
  }else if(f.members===2){
    f.damageButton=hitArea(f,13,7+i*101,550,67,damage);
    f.powerButton=hitArea(f,101,74+i*101,357,32,charge);
    const portraitEnd=hitArea(f,14,74+i*101,87,26,damage);
    portraitEnd.tabIndex=-1;portraitEnd.setAttribute('aria-label','Dano em '+names[f.id]);
  }else{
    const {x,y,r}=compactLayout(i,f.members);
    f.damageButton=hitArea(f,x-r-6,y-r-5,2*r+12,2*r+10,damage);
    f.powerButton=hitArea(f,x-40,y+25,80,34,charge);
  }
  announce(f);
}
function stopDemo(){
  playing=false;
  demo.setAttribute('aria-pressed','false');demo.textContent='Demonstração';
}
function setPause(state){
  paused=state;
  pause.textContent=paused?'Continuar':'Pausar';
}
function setup(n,full=false) {
  clearTimeout(endTimer);
  document.querySelector('#result').textContent='Vitória';
  sizes=Array.isArray(n)?n:[n,n];
  count=Math.max(...sizes);
  stopDemo();setPause(false);
  pieces=[];fighters=[];seconds=99;now=0;
  targets.replaceChildren();
  modes.forEach((b,i)=>b.setAttribute('aria-pressed',String(sizes.every(n=>n===i+1))));
  for(let side=0;side<2;side++)for(let slot=0;slot<sizes[side];slot++){
    const hp=full?100:[[100,71,46,19],[78,39,94,57]][side][slot];
    const power=full?0:[[225,115,300,58],[155,266,65,210]][side][slot];
    const f={side,slot,members:sizes[side],id:lineup[side][slot],hp,trail:hp,power};
    fighters.push(f);bindFighter(f);
  }
  live.textContent=sizes.join(' contra ')+' · '+arenas[arena];
  fieldDirty=dirty=true;
  renderHud();
}
function startDemo(){
  if(playing){stopDemo();return;}
  setup(sizes);
  playing=true;nextHit=750;
  demo.setAttribute('aria-pressed','true');demo.textContent='Parar demo';
}
function tick(time) {
  const dt=Math.max(0,Math.min(100,time-last));
  last=time;
  if(!paused)now+=dt;
  else if(!dirty){ requestAnimationFrame(tick); return; }
  const remaining=99-Math.floor(now/1000);
  if(seconds!==Math.max(0,remaining)){
    seconds=Math.max(0,remaining);dirty=true;
  }
  if(playing&&now>=nextHit){
    const f=fighters[0];
    damage(f);
    if(f.hp&&f.power<300)charge(f);
    nextHit+=850;
    if(!f.hp)stopDemo();
  }
  for(const f of fighters)if(f.trail>f.hp&&now-f.hitTime>195){
    f.trail=Math.max(f.hp,f.trail-dt*.085);dirty=true;
  }
  if(dirty)renderHud();
  fx.clearRect(0,0,1280,720);
  if(!reduce.matches){
    sweep(fx,now,panes);
    sparkles.forEach(([x,y,r],i)=>{
      const brightness=Math.max(0,Math.sin(now*.0025+i*2.32))**10;
      if(brightness>.01)star(fx,x,y,r*brightness,now*.0005);
    });
    debris();
  }
  requestAnimationFrame(tick);
}
loadArt(['retratos','poses','arenas']).then(()=>{
  modes.forEach((b,i)=>b.onclick=()=>setup(i+1));
  document.querySelector('#reset').onclick=()=>setup(sizes,true);
  document.querySelector('#change').onclick=()=>{
    arena=(arena+1)%arenas.length;fieldDirty=dirty=true;live.textContent=arenas[arena];
  };
  pause.onclick=()=>setPause(!paused);
  demo.onclick=startDemo;
  document.querySelector('#result').onclick=()=>{
    const total=side=>fighters.reduce((sum,f)=>sum+(f.side===side?f.hp:0),0)/sizes[side];
    victory(+(total(1)>total(0)));
  };
  document.addEventListener('keydown',e=>{
    if(e.altKey||e.ctrlKey||e.metaKey||e.repeat)return;
    if(/^[1-4]$/.test(e.key))setup(+e.key);
    else if(e.key==='r')setup(sizes,true);
    else if(e.key==='d')startDemo();
    else if(e.key==='v')document.querySelector('#result').click();
    else if(e.key==='p')setPause(!paused);
    else if(e.key==='Escape'){
      location.href=matchPreview.selection(entrants(),arena);
    }
  });
  arena=matchPreview.arena(1);
  setup(matchPreview.teams(1).map(t=>t.length),query.has('match'));
  last=performance.now();
  requestAnimationFrame(tick);
}).catch(error=>{
  document.querySelector('#hint').textContent='Falha ao carregar o HUD. Verifique os arquivos da prévia.';
  console.error(error);
});
