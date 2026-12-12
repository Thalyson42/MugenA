const names = ['KAI','NAYA','JAGUAR','AYAME','BRONX','FREYA','REN','ATLAS',
  'MEI','GOU','JET','AXEL','ONI','REX','SOL','ZERO'];
const arenas = ['SUNSET SHRINE','NEON CITY','LOST FALLS','SKY TEMPLE'];
const files = ['mugena','retratos','poses','arenas'];
const art = {};
const selectionView = document.querySelector('#selection');
const actions = document.querySelector('#actions');
const statusText = document.querySelector('output');
const params = new URLSearchParams(location.search);
const size = key => Math.min(4,Math.max(1,parseInt(params.get(key)||params.get('times'),10)||2));
const preset = [[0,1,2,9],[3,5,7,14]];
const teams = [preset[0].slice(0,size('p1')),preset[1].slice(0,size('p2'))];
let side=0, slot=0, arena=0, phase='pick', loaded=false;
const selected = [0,0];
let hits = [];
let backing;
// As posições são em unidades do motif. As regiões de toque seguem o recorte do vidro.
function control(title,x,y,w,h,run,shape=null) {
  const b=document.createElement('button');
  b.setAttribute('aria-label',title);
  b.type='button';
  Object.assign(b.style,{left:x/12.8+'%',top:y/7.2+'%',width:w/12.8+'%',height:h/7.2+'%'});
  if (shape) b.style.clipPath='polygon('+shape.map(([a,z])=>((a-x)*100/w)+'% '+((z-y)*100/h)+'%').join(',')+')';
  b.addEventListener('click',()=>{run(); render();});
  hits.push(b);
}
function atlas(id,x,y,w,h,flip=false,sprite=false) {
  const [a,b]=[id%4,Math.floor(id/4)];
  const tex=sprite?art.poses:art.retratos;
  const cell=tex.width/4;
  // Os sprites avançam alguns pixels para fora do quadrante nominal.
  const rows=[0,318,630,934,1254];
  let src = [a*cell+3,b*cell+3,cell-6,cell-6];
  if(sprite) {
    const borders = [
      [0,308],[310,624],[622,940],[940,1254],
      [0,312],[316,614],[612,915],[915,1254],
      [0,305],[302,625],[625,916],[885,1254],
      [0,317],[298,627],[604,941],[901,1254]
    ];
    const [l,r]=borders[id];
    src=[l,rows[b],r-l,rows[b+1]-rows[b]];
  }
  ctx.save();
  ctx.translate(flip?x+w:x,y); if (flip) ctx.scale(-1,1);
  if(sprite) {
    ctx.shadowColor=ink;ctx.shadowBlur=2;ctx.shadowOffsetY=4;
    const ratio=Math.min(w/src[2],h/src[3]);
    w=src[2]*ratio;h=src[3]*ratio;
    // Separa pés e punhos que ultrapassam as divisões da prancha.
    const contours = {
      8:[[0,630],[306,630],[306,758],[296,851],[300,934],[0,934]],
      9:[[310,630],[625,630],[625,934],[302,934],[302,792],[311,749]],
      10:[[625,630],[916,630],[916,783],[880,882],[880,934],[625,934]],
      11:[[928,630],[1254,630],[1254,934],[885,934],[885,850],[920,788]],
      12:[[0,935],[317,935],[317,1136],[292,1254],[0,1254]],
      13:[[334,934],[627,934],[627,1111],[597,1254],[298,1254],[298,1130],[325,1074]],
      14:[[637,935],[940,935],[940,1085],[886,1218],[886,1254],[604,1254],[604,1170],[637,1112]],
      15:[[948,934],[1254,934],[1254,1254],[901,1254],[901,1198],[948,1090]]
    };
    if (contours[id]) ctx.clip(loop(contours[id].map(([u,v])=>[(u-src[0])*ratio,(v-src[1])*ratio])));
  }
  ctx.drawImage(tex,...src,0,0,w,h);
  ctx.restore();
}
function arrow(x,y,dir,col) {
  const pts=[[-10,-15],[11,0],[-10,15],[-5,0]].map(([u,v])=>[x+u*dir,y+v]);
  poly(pts,col,ink,5);poly(pts,col);
}
function header() {
  poly([[433,68],[575,37],[785,38],[805,61],[655,74]],ink);
  type('PLAYER',515,49,48,gold,246,-.033);
  type('SELECT',755,43,48,'silver',246,-.033);
  star(ctx,857,18,10);
  for (let i=0;i<2;i++) {
    const x=1101+i*113;
    const change=()=>teamSize(i);
    poly([[x-22,21],[x+33,16],[x+21,66],[x-32,71]],ink,colors[i],2);
    type(String(teams[i].length),x,42,31,colors[i]);
    arrow(x+(i?45:-45),43,i?1:-1,colors[i]);
    control('P'+(i+1)+' · '+teams[i].length+' lutadores. Alterar tamanho',x-(i?32:62),4,94,76,change);
  }
  type('VS',1158,46,23);
  control('Voltar ao menu',0,0,260,83,()=>location.href='./index.html');
}
// Cada linha desce e se aproxima do centro. Os quatro desenhos variam o corte do caco.
const layout = [
  [],
  [[52,163,360]],
  [[56,122,279],[165,391,235]],
  [[64,103,214],[119,300,193],[177,481,177]],
  [[70,98,164],[113,240,159],[157,380,156],[201,519,142]]
];
const outlines=[
  [[0,.28],[.33,.045],[.95,0],[.91,.18],[1,.56],[.81,.88],[.29,1],[.05,.78]],
  [[0,.39],[.19,.025],[.84,0],[1,.22],[.92,.83],[.63,1],[.13,.9]],
  [[0,.17],[.64,0],[1,.21],[.91,.68],[.98,.8],[.48,1],[.1,.87]],
  [[0,.29],[.42,.01],[1,.07],[.91,.8],[.6,1],[.08,.94]]
];
const active=()=>phase==='pick';
function portraits(t) {
  const team=teams[t], count=team.length;
  for(let n=0;n<count;n++){
    const id=team[n], [left,y,w]=layout[count][n], h=w*.87;
    const x=t?1280-left-w:left;
    const flip=u=>t?1280-u:u;
    const focus=active()&&n===selected[t];
    const now=focus&&side===t;
    const pts=outlines[n].map(([a,b])=>[flip(left+w*a),y+h*b]);
    if(t)pts.reverse();
    glass(pts,[x,y,w,h],()=>{
      atlas(id,x,y-(w-h)*.49,w,w,!!t);
    },{depth:w*.026,glint:t?4:1,color:now?colors[t]:null});
    const s=w*(count>2?.68:.74);
    const sx=Math.max(1,left-s*.51),sy=y+h-s*.76;
    atlas(id,t?1280-sx-s:sx,sy,s,s,!!t,true);
    const labelH=w*.133;
    const labelY=y+labelH*.065;
    const nameX=flip(left+w*.6);
    const angle=(t?1:-1)*.076;
    type(names[id],nameX,labelY,labelH,'silver',w*.72,angle);
    const tx=flip(left+w*.118);
    type('P'+(t+1),tx,labelY+w*.048,labelH*.69,colors[t],w*.24,angle);
    control('P'+(t+1)+' · posição '+(n+1)+' · '+names[id],Math.min(x,t?1280-sx-s:sx),y-16,
      w+Math.max(0,left-sx),h+16+s*.24,()=>edit(t,n));
  }
}
// Vértices partilhados mantêm a silhueta de uma única placa estilhaçada.
const joints=[
  [[441,118],[532,137],[646,106],[744,132],[833,116]],
  [[423,221],[546,214],[630,239],[737,216],[856,225]],
  [[450,331],[519,340],[655,319],[761,338],[832,317]],
  [[424,422],[545,431],[633,419],[732,433],[858,423]],
  [[449,544],[530,514],[646,543],[751,511],[831,541]]
];
function tile(i) {
  const a=i%4,b=Math.floor(i/4);
  const corners=[joints[b][a],joints[b][a+1],joints[b+1][a+1],joints[b+1][a]];
  const xs=corners.map(p=>p[0]),ys=corners.map(p=>p[1]);
  const x=Math.min(...xs),y=Math.min(...ys),w=Math.max(...xs)-x,h=Math.max(...ys)-y;
  const mx=x+w/2,my=y+h/2;
  const pts=corners.map(([u,v])=>[mx+(u-mx)*.945,my+(v-my)*.945]);
  // Algumas bordas lascadas interrompem a malha, sem invadir o rosto.
  if([1,6,8,11,14].includes(i)) {
    const [p,q]=pts.slice(2);
    const edge=(t,d)=>[p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t-d];
    pts.splice(3,0,edge(.26,0),edge(.35,7),edge(.38,3),edge(.55,1));
  }
  const flags=[0,1].filter(t=>teams[t][selected[t]]===i);
  const col=flags.length?colors[flags.includes(side)?side:flags[0]]:null;
  const dim=!active();
  const s=Math.max(w,h)*.98;
  glass(pts,[x,y,w,h],()=>{
    atlas(i,mx-s*.5,my-s*.5,s,s,a>1);
    if(dim)poly(pts,'#0b224662');
  },{color:col,grid:true,depth:3,glint:i%5===0?0:null});
  if(col){
    paint(loop(pts),null,col,5);
    for(const t of flags){
      const X=pts[t][0]+(t?-5:5),Y=pts[t][1]+3;
      poly([[X-25,Y-14],[X+24,Y-14],[X+16,Y+13],[X-32,Y+13]],colors[t],ink,3);
      type('P'+(t+1),X-3,Y-1,17,colors[t]);
    }
  }
  control('Escolher '+names[i],x,y,w,h,()=>choose(i),pts);
}
function grid(){
  const focused=teams.map((team,t)=>team[selected[t]]);
  for(let i=0;i<16;i++) if(!focused.includes(i)) tile(i);
  for(const id of new Set(focused)) tile(id);
}
function stage() {
  const path=[[409,591],[508,557],[746,564],[859,545],[888,609],[842,667],[598,685],[429,658],[392,625]];
  glass(path,[392,545,496,141],()=>{
    ctx.drawImage(art.arenas,100,arena*313.5+6,1054,301,392,545,496,142);
  },{color:phase==='stage'?gold:null,depth:5,glint:4});
  type('STAGE',640,560,19,gold);
  type(arenas[arena],640,672,28,'silver',357,-.036);
  const step=direction=>{arena=(arena+4+direction)%4; if(phase==='ready')phase='stage';};
  arrow(370,612,-1,gold);arrow(910,612,1,gold);
  control('Cenário anterior',339,569,60,99,()=>step(-1));
  control('Próximo cenário',881,569,60,99,()=>step(1));
  control('Cenário · '+arenas[arena],399,555,482,150,()=>{if(phase==='stage')confirmPick();else step(1);});
}
function ends() {
  const next=phase==='ready'?'RESET':active()?'P'+(side+1)+' LOCK IN':'CONFIRM';
  for(const t of [0,1]){
    ctx.save();if(t){ctx.translate(1280,0);ctx.scale(-1,1);}
    poly([[0,654],[214,666],[185,714],[0,720]],ink);
    poly([[0,660],[204,669],[181,708],[0,720]],t?colors[side]:'#274065');
    poly([[0,661],[204,669],[0,665]],ice);
    ctx.restore();
    arrow(t?1247:29,685,t?1:-1,t?ice:gold);
    type(t?next:'BACK',t?1157:108,685,t?19:21,'silver',t?143:116,t?-.03:.03);
  }
  control('Voltar',0,646,190,74,back);
  control(phase==='ready'?'Reiniciar':'Confirmar',1086,646,194,74,confirmPick);
}
function render() {
  if(!loaded)return;
  const focus=actions.contains(document.activeElement)&&document.activeElement.matches(':focus-visible')
    ? document.activeElement.getAttribute('aria-label') : null;
  hits=[];sparkles=[];panes=[];
  ctx.clearRect(0,0,1280,720);
  if (!backing) {
    backdrop(art.mugena);
    backing = document.createElement('canvas');
    backing.width=ctx.canvas.width;
    backing.height=ctx.canvas.height;
    backing.getContext('2d').drawImage(ctx.canvas,0,0);
  } else ctx.drawImage(backing,0,0,1280,720);
  portraits(0);portraits(1);
  const firstTile = panes.length;
  grid();
  if (phase === 'ready') panes.length=firstTile;
  stage();header();ends();
  if(phase==='ready'){
    poly([[380,298],[927,272],[884,371],[370,392]],ink,gold,4);
    type('READY',640,324,65,gold,410,-.055);
  }
  actions.replaceChildren(...hits);
  if(focus) hits.find(b=>b.getAttribute("aria-label")===focus)?.focus({preventScroll:true});
  statusText.textContent=active()?'P'+(side+1)+' · '+names[teams[side][slot]]:phase==='stage'?arenas[arena]:'Equipes prontas';
}
function edit(t,n) {
  side=t;slot=n;selected[t]=n;phase='pick';
}
function teamSize(t) {
  const team=teams[t];
  if(team.length===4)team.length=1;
  else team.push(preset[t][team.length]);
  edit(t,0);
}
function choose(i) {
  if (!active()) edit(side,selected[side]);
  if(teams[side][slot]===i) confirmPick();
  else teams[side][slot]=i;
}
function confirmPick() {
  if(phase==='ready'){
    teams.forEach((team,t)=>team.splice(0,team.length,...preset[t].slice(0,team.length)));
    arena=0;selected[1]=0;edit(0,0);
  }else if(phase==='stage') phase='ready';
  else if(slot+1<teams[side].length) edit(side,slot+1);
  else if(side===0) edit(1,0);
  else phase='stage';
}
function back() {
  if(phase==='ready')phase='stage';
  else if(phase==='stage')edit(1,teams[1].length-1);
  else if(slot>0)edit(side,slot-1);
  else if(side===1)edit(0,teams[0].length-1);
  else location.href='./index.html';
}
document.addEventListener('keydown',e=>{
  if(selectionView.hidden||!loaded||e.altKey||e.ctrlKey||e.metaKey)return;
  if(e.repeat&&['Enter',' '].includes(e.key))return;
  if(e.target.matches('button')&&['Enter',' '].includes(e.key)) return;
  const k=e.key;
  if(k==='Escape'||k==='Backspace')back();
  else if(k==='Enter'||k===' ')confirmPick();
  else if(k==='1'||k==='2')edit(+k-1,selected[+k-1]);
  else if(k.startsWith('Arrow')){
    const dx=+(k==='ArrowRight')-+(k==='ArrowLeft');
    const dy=+(k==='ArrowDown')-+(k==='ArrowUp');
    if(active()){
      const team=teams[side], i=team[slot];
      team[slot]=4*((Math.floor(i/4)+dy+4)%4)+(i+dx+4)%4;
    }else if(phase==='stage')arena=(arena+4+dx+dy)%4;
  }else return;
  e.preventDefault();
  render();
});
// O menu começa a decodificar as pranchas antes da confirmação.
const selectionImages = Promise.all(files.map(async name=>{
  const img = new Image();
  img.src = name+'.webp';
  await img.decode();
  art[name]=img;
})).then(()=>true,()=>false);

async function prepareSelection(count) {
  if (count) {
    for (let t=0; t<2; t++) teams[t]=preset[t].slice(0,count);
  }
  if (!await selectionImages) throw new Error('Falha ao carregar a seleção.');
  loaded=true;
  render();
}

function revealSelection() {
  selectionView.hidden=false;
  document.querySelector('main').classList.add('selecting');
  document.querySelector('main').setAttribute('aria-label','Seleção de personagens');
  document.title='MugenA • Seleção de personagens';
  requestAnimationFrame(reflections);
}

if (!selectionView.hidden) {
  prepareSelection().then(revealSelection).catch(error=>{
    statusText.className='';
    statusText.textContent=error.message;
  });
}
