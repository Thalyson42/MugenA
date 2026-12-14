// Render the same vector layers as fight.html. No demonstration portraits,
// arenas or fighters are packed. Positions use the preview's 1280x720 grid.
() => {
  window.requestAnimationFrame=()=>0;
  ctx.canvas.width=1280;ctx.canvas.height=720;
  ctx.lineJoin='round';
  const sprites=[];
  const clear=()=>ctx.clearRect(0,0,1280,720);
  function save(group,id,x,y,w,h){
    const rgba=ctx.getImageData(x,y,w,h).data;
    const pixels=new Uint8Array(w*h);
    const palette=new Uint8Array(1024);
    // Reserve index zero for transparency on the software renderer.
    const histogram=new Map();
    const bucket=i=>((rgba[i]>>3)<<10)|((rgba[i+1]>>3)<<5)|(rgba[i+2]>>3);
    for(let i=0;i<rgba.length;i+=4)if(rgba[i+3]>105){
      const key=bucket(i);
      histogram.set(key,(histogram.get(key)||0)+1);
    }
    const sorted=Array.from(histogram.keys()).sort((a,b)=>histogram.get(b)-histogram.get(a));
    const lookup=new Map();
    for(let j=0;j<sorted.length;j++){
      const key=sorted[j], r=(key>>10)*8+4,g=((key>>5)&31)*8+4,b=(key&31)*8+4;
      if(j<255){
        palette.set([r,g,b,255],(j+1)*4);lookup.set(key,j+1);
      }else{
        let best=1e9;
        for(let k=4;k<1024;k+=4){
          const dist=(palette[k]-r)**2+(palette[k+1]-g)**2+(palette[k+2]-b)**2;
          if(dist<best){best=dist;lookup.set(key,k/4);}
        }
      }
    }
    for(let i=0;i<pixels.length;i++)pixels[i]=lookup.get(bucket(i*4))*(rgba[i*4+3]>105);
    const encode=buf=>{
      let raw='';
      for(let k=0;k<buf.length;k+=16384)raw+=String.fromCharCode(...buf.subarray(k,k+16384));
      return btoa(raw);
    };
    sprites.push([group,id,w,h,encode(palette),encode(pixels)]);
  }
  // Only the frame and fixed labels. The runtime supplies the dynamic text.
  const drawType=type,drawLabel=label,drawPortrait=portrait;
  type=(word,...args)=>{if(word==='TIME')drawType(word,...args);};
  clear();clockFace(false);save(1,0,520,4,240,128);
  clear();clockFace(true);save(1,7,520,4,240,128);
  for(let i=0;i<8;i++){
    clear();drawType('P'+(i+1),24,16,17,colors[i%2],35);
    save(2,i+1,0,0,48,32);
  }
  type=drawType;
  label=(f,word,...args)=>{if((count<3&&(word==='P1'||word==='P2'))||word==='POWER')drawLabel(f,word,...args);};
  atlas=()=>{};
  portrait=(f,...args)=>drawPortrait({...f,hp:100},...args);
  const bars=health,arcHud=compactHud;
  const layout={};
  const configs=[
    // size, slot, base frame, life, power, portrait, name, level
    [1,0,[6,4,590,136],[127,52,447,25],[98,661,337,27],[18,16,125,116],[200,27,27,185],[66,666,44]],
    [2,0,[6,3,590,100],[98,42,476,19],[103,80,244,13],[18,12,92,83],[155,24,21,155],[363,86,23]],
    [2,1,[6,104,590,100],[98,143,476,19],[103,181,244,13],[18,113,92,83],[155,125,21,155],[363,187,23]]
  ];
  for(count of [3,4]){
    const {x,y,r,w,px,py}=compactLayout(0), half=r-17;
    configs.push([count,0,[px-4,0,w+8,195],[x-r,y-r,2*r,2*r],[x-40,y+24,80,r-23],
      [x-half,y-half,2*half,2*half],[x,py+11,19,w-32],[x,128,26]]);
  }
  for(const [j,[size,slot,box,hp,pw,face,name,level]] of configs.entries()){
    count=size;
    const id=['Single','Simul 2.1','Simul 2.2','Simul 3','Simul 4'][j];
    layout[id]={frame:box.slice(0,2),life:hp,power:pw,face,name,level};
    if(size>2){
      const {x,y,r}=compactLayout(0);
      layout[id].player=[x,y-r+7];
      layout[id].spacing=[compactLayout(1).x-x];
    }
    const f={id:0,slot,hp:0,side:0,power:0,trail:0};
    const draw=()=>size>2?arcHud(f):railHud(f);
    for(let t=0;t<2;t++){
      clear();f.side=t;draw();
      save(10+j,t,...box);
      if(size===1)save(15,t,3,621,470,96);
    }
    // A second native drawing for 20:9 keeps fractures and reflections
    // continuous over the longer rails. Both team slots share the same glass.
    if(size<=2){
      for(let t=0;t<2;t++){
        clear();f.side=t;railHud(f,160);
        save(70+j,t,box[0],box[1],box[2]+160,box[3]);
      }
    }
    f.side=0;
    // The game draws its own portrait. Bake the film over black for additive blending.
    const [,,w,h]=face;
    clear();
    atlas=()=>{ctx.fillStyle='black';ctx.fillRect(0,0,w,h);};
    portrait(f,0,0,w,h,size>=3);
    save(35+j,0,0,0,w,h);
    atlas=()=>{};
    const drawHealth=()=>{
      if(size>2){
        // Extract the annular glass alone, leaving the portrait aperture clear.
        draw();
        ctx.save();ctx.globalCompositeOperation='destination-in';paint(f.skin.path,'white');ctx.restore();
      }else bars(f,...hp);
    };
    for(let k=1;k<=40;k++){
      clear(); f.hp=f.trail=2.5*k;
      drawHealth();
      save(20+j,k,...hp);
      if(j<2){
        clear();bars(f,hp[0],hp[1],hp[2]+160,hp[3]);
        save(80+j,k,hp[0],hp[1],hp[2]+160,hp[3]);
      }
    }
    if(size>2){
      const {x,y,r}=compactLayout(0);
      for(let k=1;k<=40;k++){
        clear();ringCharge(x,y,r,k/40);save(60+j,k,...pw);
      }
    }
    f.power=300;
    clear();draw();save(30+j,0,...pw);
  }
  for(const [j,color] of ['silver',gold,blue].entries()){
    const chars=j===0?'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-':'0123456789';
    for(const c of chars){
      clear();type(c,32,31,42,color);
      save(40+j,c.charCodeAt(0),0,0,64,64);
    }
  }
  clear();type('KO',42,24,27,gold);save(1,1,0,0,84,52);
  clear();type('MAX',42,24,21,gold);save(1,2,0,0,84,52);
  clear();circle(32,32,9,gold,ink,2);star(ctx,30,30,7);save(1,3,16,16,32,32);
  clear();poly([[1,1],[20,5],[11,29]],'#84d7fc',ink,1.6);
  poly([[1,1],[20,5],[8,9]],ice);save(1,4,0,0,22,31);
  clear();star(ctx,14,14,9);save(1,5,0,0,28,28);
  // Symmetric around the same (640,73) anchor as the digits, independent of font metrics.
  clear();
  const infinity=new Path2D('M30 30 C22 19 18 18 14 18 C1 18 1 42 14 42 C24 42 36 18 46 18 C59 18 59 42 46 42 C42 42 38 41 30 30 Z');
  paint(infinity,null,ink,10);
  paint(infinity,null,gradient(0,17,0,43,'#fff','#b2e9ff','#fff'),6);
  save(1,6,0,0,60,60);
  glyphs['+']=new Path2D('M2.5 1H4.5V4H7V6H4.5V9H2.5V6H0V4H2.5Z');
  for(const [i,color] of ['silver',gold,blue].entries()){
    for(const c of i===0 ? '+' : 'ABCDEFGHIJKLMNOPQRSTUVWXYZ-+'){
      clear();type(c,32,31,42,color);save(40+i,c.charCodeAt(0),0,0,64,64);
    }
  }
  // Pause overlays. The pane and the bright bevel are separate so the
  // stage can show through without washing out the edge or typography.
  const pane=loop([[5,29],[38,7],[365,4],[395,24],[388,236],[359,256],[24,251],[9,230]]);
  clear();
  paint(pane,gradient(0,0,88,260,'#184167','#071529','#091d38','#145071'));
  withClip(pane,()=>{
    for(const [x,w,a] of [[121,41,.12],[169,8,.28],[185,4,.11],[349,76,.08],[455,19,.15]]){
      ctx.globalAlpha=a;
      poly([[x,0],[x+w,0],[x+w-162,260],[x-162,260]],ice);
    }
    ctx.globalAlpha=1;
    poly([[0,205],[0,260],[259,260]],'#53bde326');
    poly([[396,0],[273,260],[400,260]],'#5caaff14');
    poly([[0,0],[0,59],[375,0]],'#b9e9ff1c');
  });
  save(50,0,0,0,400,260);
  clear();
  paint(pane,null,ink,7);
  paint(pane,null,gradient(0,0,75,260,ice,'#4acaff','#42648b','#6bddff',ice),3.6);
  poly([[7,31],[38,8],[230,6],[42,12]],'#fff');
  poly([[392,28],[386,235],[358,254],[382,231]],'#8cedff');
  poly([[12,159],[13,229],[26,249]],ice);
  star(ctx,52,9,10);star(ctx,368,249,8);
  save(50,1,0,0,400,260);
  clear();
  const focus=loop([[3,17],[25,3],[364,2],[386,10],[377,29],[352,33],[21,32]]);
  paint(focus,gradient(0,0,0,34,'#b56722','#663620','#281d28'),ink,4);
  paint(focus,null,'#ffc543',2.4);
  dots(focus,0,0,86,34,4,'#ffbc4575');
  dots(focus,321,0,69,34,4,'#ffbc4575');
  poly([[183,4],[230,4],[212,31],[165,31]],'#ffffff36');
  poly([[237,4],[244,4],[226,31],[219,31]],'#ffffff44');
  save(50,2,0,0,390,36);
  clear();poly([[2,2],[14,11],[2,20]],gold,ink,3);save(50,3,0,0,16,22);
  for(const [i,text] of ['PAUSE','TRAINING','DEBUG','LEAVE FIGHT'].entries()){
    clear();
    const w=[68,98,70,115][i];
    for(const sign of [-1,1]){
      ctx.save();ctx.translate(158,24);ctx.scale(sign,1);
      poly([[w-20,-10],[154,-14],[w+4,-1],[w-20,0]],gold,ink,3);
      poly([[w-20,3],[133,1],[w+2,10],[w-20,10]],'#e04a29',ink,3);
      ctx.restore();
    }
    type(text,158,22,32,gold,w*2);
    save(50,4+i,0,0,316,50);
  }
  for(const [i,back] of ['RESUME','BACK'].entries()){
    clear();
    poly([[4,13],[23,1],[200,1],[215,13],[198,31],[15,31]],ink,'#90dbfc',1.5);
    for(const [x,key,fill] of [[31,'A',gold],[125,'B',blue]]){
      circle(x,16,12,fill,ink,2); type(key,x,15,13);
    }
    type('CONFIRM',77,15,12,'silver',59);
    type(back,169,15,12,'silver',53);
    save(50,8+i,0,0,220,34);
  }
  return {sprites,layout};
}
