// Render with the same drawing primitives as the interactive mockups.
async () => {
  await loadArt(['mugena']);
  const output = [];
  function reset(w=1280,h=720) {
    ctx.canvas.width=w; ctx.canvas.height=h; ctx.lineJoin='round';
    panes=[]; sparkles=[];
  }
  function save(g,n=0) {output.push([g,n,ctx.canvas.toDataURL().split(',')[1]]);}
  const photos=await Promise.all(Array.from({length:44},async (_,i)=>{
    const img=new Image();
    img.src='quadros/'+String(i+1).padStart(2,'0')+'.webp';
    await img.decode(); return img;
  }));
  // The translation vectors (4,-1) and (4,16) in strip coordinates
  // are exactly (1360,0) and (0,5440) on screen. Draw neighbours over
  // each edge, then split the seamless strip below the GPU texture limit.
  const strip=document.createElement('canvas');
  strip.width=1360; strip.height=5440;
  const c=strip.getContext('2d');
  c.fillStyle='white';c.fillRect(0,0,1360,5440);
  for(let a=-1;a<=1;a++)for(let b=-1;b<=1;b++){
    c.setTransform(1,.25,-.25,1,1360*a,5440*b);
    let index=0;
    for(let j=0;j<17;j++){
      const widths=[0,2,5,7,10,12,15].includes(j)?[2,2]:[[1,2,1],[2,1,1],[1,1,2]][j%3];
      let x=0;
      for(const units of widths){
        const img=photos[index++],y=320*j,w=units*320;
        const scale=Math.max((w-16)/img.width,304/img.height);
        const sw=(w-16)/scale,sh=304/scale;
        c.fillStyle='#0a0a0a';c.fillRect(x+4,y+4,w-8,312);
        c.drawImage(img,(img.width-sw)/2,(img.height-sh)/2,sw,sh,x+8,y+8,w-16,304);
        x+=w;
      }
    }
    if(index!==photos.length)throw Error('Missing comic panels');
  }
  for(let i=0;i<4;i++){
    reset(1360,1360);ctx.drawImage(strip,0,-1360*i);save(1,i);
  }
  window.comicStrip=strip;
  function base(){
    reset();ctx.drawImage(strip,0,-540);
    ctx.fillStyle='#0a1e48b0';ctx.fillRect(0,0,1280,720);
    backdrop(art.mugena);
  }
  function panel(cx,cy,w,h,col,side=0,artwork=()=>{}){
    const pts=[[-.50,-.34],[-.36,-.49],[.34,-.5],[.5,-.39],[.48,.34],[.28,.50],[-.41,.45],[-.48,.25]]
      .map(([x,y])=>[cx+(side?-1:1)*x*w,cy+y*h]);
    glass(pts,[cx-w/2,cy-h/2,w,h],artwork,{color:col,glint:1,depth:6});
  }
  base();
  type('PLAYER',515,50,47,gold,239,-.033); type('SELECT',760,43,47,'silver',235,-.033);
  for(let i=0;i<2;i++){
    const x=i?1060:220;
    panel(x,354,346,443,colors[i],i);
    type('P'+(i+1),x,109,33,colors[i]);
  }
  panel(640,642,842,108,null); type('STAGE',640,592,23,gold);
  for(const d of [-1,1]){
    const x=640+d*360;
    poly([[x,628],[x+20*d,642],[x,656]],gold,ink,4);
  }
  save(2);
  for(const [group,size] of [[20,100],[21,50]]){
    reset(size,size);ctx.scale(size/100,size/100);
    glass([[3,17],[18,3],[92,4],[97,80],[83,97],[4,96]],[0,0,100,100],()=>{},{grid:true,depth:3});
    save(group);
    ctx.fillStyle=ice;ctx.font='italic 900 74px sans-serif';ctx.fillText('?',30,77);save(group,1);
    for(let i=0;i<4;i++){
      reset(size,size);ctx.scale(size/100,size/100);
      const col=colors[i%2];
      const rim=loop([[4,16],[17,3],[94,4],[96,83],[82,96],[4,95]]);
      paint(rim,null,ink,9);paint(rim,null,col,6);paint(rim,null,ice,1.2);
      poly([[1,1],[47,1],[1,40]],col,ink,2);type('P'+(i%2+1),15,12,13,'silver',21);
      if(i>=2)poly([[52,72],[62,62],[72,73],[93,43],[98,55],[74,93]],col,ink,3);
      save(group,i+2);
    }
  }
  reset(312,244);panel(156,120,296,224,blue);type('TEAM',155,43,26,gold);save(22);
  for(let i=1;i<=3;i++){
    reset(22,22);
    poly(i===1?[[2,2],[20,11],[2,20]]:[[11,2],[20,11],[11,20],[2,11]],i===3?'#304767':gold,ice,1);
    save(22,i);
  }
  base();
  panel(640,359,636,706,null);
  for(let i=0;i<6;i++){
    const x=i<3?17:997,y=100+(i%3)*174;
    panel(x+133,y+72,260,144,null,i>=3,()=>{
      ctx.save();ctx.translate(x,y);ctx.scale(.84,.89);optionArt[i]();ctx.restore();
    });
  }
  save(3);
  base();
  for(const i of [0,1]){
    const x=i?1000:280;
    panel(x,285,414,436,colors[i],i);
    type('P'+(i+1),x,71,36,colors[i]);
    panel(x,561,365,126,colors[i],i);
  }
  window.drawClash(1);
  type('LOADING',640,604,30,gold,233,-.03);
  panel(640,659,770,50,null); save(4);
  for(let i=1;i<=22;i++){
    reset(682,16);
    for(let j=0;j<i;j++){
      const x=j*31;poly([[x,16],[x+7,0],[x+31,0],[x+24,16]],j<16?blue:gold);
    }
    save(40,i);
  }
  base();window.drawVictory();
  panel(311,331,477,491,gold);
  panel(311,611,468,123,gold);
  panel(912,421,586,315,blue,1);
  type('WINNER',310,81,39,gold,296,-.05);
  save(5);
  // Thin partial reflections drawn above the live portraits on layer 1.
  for(const [id,boxes] of [[2,[[220,318,238,258],[1060,318,238,258]]],
                           [4,[[280,279,308,341],[1000,279,308,341]]],
                           [5,[[311,321,357,395]]]]){
    reset();
    for(const [x,y,w,h] of boxes){
      const l=x-w/2,t=y-h/2;
      poly([[l+w*.38,t],[l+w*.58,t],[l,t+h*.78],[l,t+h*.54]],ice);
      poly([[l+w*.66,t],[l+w*.69,t],[l,t+h*.95],[l,t+h*.91]],ice);
      star(ctx,l+w*.77,t+21,14);
    }
    save(6,id);
  }
  for(let b=0;b<3;b++){
    reset(20*16,28*6);
    for(let i=33;i<=126;i++){
      const x=(i%16)*20+10,y=Math.floor((i-32)/16)*28+13;
      const ch=String.fromCharCode(i).toUpperCase(),col=['silver',gold,blue][b];
      if(glyphs[ch])type(ch,x,y,20,col,16);
      else {
        ctx.textAlign='center';ctx.fillStyle=b?col:ice;
        ctx.font='bold 18px sans-serif';ctx.fillText(ch,x,y+7,18);
      }
    }
    save(90,b);
  }
  return output;
}
