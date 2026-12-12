// The native UI draws live SFF portraits and values between these layers.
async () => {
  await loadArt(['mugena']);
  const drawGlass=glass;
  const images = [], config = [];
  function clear() {
    ctx.canvas.width = 1280;
    ctx.canvas.height = 720;
    ctx.lineJoin = 'round';
    sparkles = []; panes = [];
  }
  function save(group, id, x=0, y=0, w=1280, h=720) {
    const cut = document.createElement('canvas');
    cut.width = w; cut.height = h;
    cut.getContext('2d').drawImage(ctx.canvas,-x,-y);
    images.push([group,id,cut.toDataURL().split(',')[1]]);
  }
  function pane(id, points, grid=false, label=null) {
    const xx=points.map(p=>p[0]), yy=points.map(p=>p[1]);
    const x=Math.floor(Math.min(...xx)), y=Math.floor(Math.min(...yy));
    const w=Math.ceil(Math.max(...xx))-x, h=Math.ceil(Math.max(...yy))-y;
    const bounds=[x-14,y-14,w+28,h+28];
    const list=points.flatMap(([u,v])=>[Math.round(u-x),Math.round(v-y)]);
    config.push('', '[Pane '+id+']', 'box = '+[x,y,w,h], 'mask = '+list);
    if(label)config.push('name = '+label.map(Math.round));
    clear();
    drawGlass(points,[x,y,w,h],()=>{},{depth:grid?3:6,grid,glint:1});
    save(10,id,...bounds);
    clear();
    withClip(loop(points),()=>{
      ctx.fillStyle='black';ctx.fillRect(x,y,w,h);
      glassFilm(ctx,x,y,w,h,grid);
    });
    paint(loop(points),null,ice,grid?2:3);
    star(ctx,...points[1],grid?5:10);
    save(11,id,...bounds);
    for(let t=0;t<2;t++) {
      clear();
      paint(loop(points),null,ink,grid?7:11);
      paint(loop(points),null,colors[t],grid?4:7);
      star(ctx,...points[t],grid?7:11);
      save(12+t,id,...bounds);
    }
  }
  clear();
  ctx.drawImage(window.comicStrip,0,-540);
  ctx.fillStyle='#102956ca';ctx.fillRect(0,0,1280,720);
  backdrop(art.mugena);
  save(1,0);
  clear();
  header();
  ctx.clearRect(1010,0,270,90);
  ends();
  ctx.clearRect(1050,640,230,80);
  poly([[1066,666],[1280,654],[1280,720],[1095,714]],ink);
  poly([[1076,669],[1280,660],[1280,720],[1099,708]],'#9a4123');
  type('CONFIRM',1160,685,21,'silver',140,-.03);
  arrow(1247,685,1,ice);
  arrow(370,612,-1,gold);arrow(910,612,1,gold);
  save(1,1);
  for(let count=1;count<=4;count++){
    for(const t of [0,1]){
      for(let n=0;n<count;n++){
        const [left,y,w]=layout[count][n], h=w*.87;
        const flip=u=>t?1280-u:u;
        const pts=outlines[n].map(([a,b])=>[flip(left+w*a),y+h*b]);
        if(t)pts.reverse();
        const id=t*10+count*(count-1)/2+n;
        pane(id,pts,false,[flip(left+w*.6),y+w*.065,w*.72,w*.133]);
        const s=w*(count>2?.68:.74);
        config.push('character = '+[flip(Math.max(1,left-s*.51)+s*.34),y+h+s*.22,s].map(Math.round));
      }
    }
  }
  // Capture exactly the paths the preview hands to its glass renderer.
  const original=glass;
  let polygon;
  glass=points=>{polygon=points;};
  for(let i=0;i<16;i++){tile(i);pane(20+i,polygon,true);}
  stage();
  const stageShape=polygon;
  glass=original;
  pane(100,stageShape);
  for(let r=0;r<8;r++)for(let c=0;c<8;c++){
    const joint=(a,b)=>[424+a*54+(b%2?5:-4),106+b*54+(a%2?5:-4)];
    const pts=[joint(c,r),joint(c+1,r),joint(c+1,r+1),joint(c,r+1)];
    const mx=424+(c+.5)*54,my=106+(r+.5)*54;
    pane(36+r*8+c,pts.map(([a,b])=>[mx+(a-mx)*.90,my+(b-my)*.90]),true);
  }
  const ui=window.exportOptions;
  for(let i=0;i<6;i++){
    ui.section(i);
    clear();ui.heading();save(30,i,355,0,570,166);
    const x=i<3?0:890;
    const y=65+(i%3)*179;
    clear();ui.category(i);save(31,i,x,y,390,213);
    ui.section((i+1)%6);
    clear();ui.category(i);save(32,i,x,y,390,213);
  }
  ui.section(0);
  for(let i=0;i<4;i++){
    clear();
    ctx.save();ctx.translate(0,337-(337+(i%2-1.5)*87));
    ui.row(i<2?{name:'',key:'difficulty',values:[1,4,8],format:()=>''}:{name:''},i%2);
    ctx.restore();
    save(33,i,354,287,572,102);
  }
  for(let n=0;n<=20;n++){
    clear();ui.meter(n);save(34,n,445,514,390,68);
  }
  clear();
  poly([[0,654],[214,666],[185,714],[0,720]],ink);
  poly([[0,660],[204,669],[181,708],[0,720]],'#274065');
  type('BACK',110,685,21);
  arrow(29,685,-1,gold);
  type('X - Y   CATEGORY',640,648,21,blue);
  type('START   DEFAULTS',1118,684,20,gold);
  save(35,0,0,619,1280,101);
  clear();
  glass([[335,269],[894,242],[945,298],[914,449],[383,474],[323,404]],
        [322,241,626,234],()=>{},{color:gold});
  save(35,1,300,220,680,274);
  return {images,config:config.join('\n').trim()};
}
