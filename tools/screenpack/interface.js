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
  backdrop(art.mugena, false);
  save(1,0);
  clear();
  header(false);
  arrow(370,612,-1,gold);arrow(910,612,1,gold);
  save(1,1);
  // Numeric palette selector. Keep the number live in the motif font.
  for(let t=0;t<2;t++){
    clear();
    const shard=[[38,26],[53,11],[112,8],[122,21],[114,47],[94,54],[47,51]];
    drawGlass(shard,[38,8,84,46],()=>{},{depth:4,glint:1});
    paint(loop(shard),null,colors[t],3);
    arrow(17,31,-1,colors[t]);
    arrow(143,31,1,colors[t]);
    save(14,t,0,0,160,64);
  }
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
  // Two independent 4x6 grids, or a centered 6x4 grid for a single cursor.
  function pageGrid(first,x,y,cols,rows,w,h) {
    function joint(col,row) {
      return [x+col*w+(row%2?4:-4), y+row*h+(col%2?5:-5)];
    }
    for(let r=0;r<rows;r++)for(let c=0;c<cols;c++) {
      const points=[joint(c,r),joint(c+1,r),joint(c+1,r+1),joint(c,r+1)];
      const mx=x+(c+.5)*w, my=y+(r+.5)*h;
      pane(first+r*cols+c,points.map(([a,b])=>[mx+(a-mx)*.9,my+(b-my)*.9]),true);
    }
  }
  pageGrid(101,424,113,4,6,51,59);
  pageGrid(125,652,113,4,6,51,59);
  pageGrid(149,424,136,6,4,72,78);
  for(let t=0;t<2;t++) {
    clear();
    const strip=[[28,30],[48,10],[158,7],[172,18],[156,46],[41,49]];
    drawGlass(strip,[28,7,144,42],()=>{},{depth:3,glint:1});
    paint(loop(strip),null,colors[t],2);
    arrow(14,28,-1,colors[t]);
    arrow(186,28,1,colors[t]);
    save(15,t,0,0,200,58);
  }
  const ui=window.exportOptions;
  clear();ui.heading(false);save(30,6,355,0,570,90);
  for(let i=0;i<6;i++){
    ui.section(i);
    clear();ui.heading(true, false);save(30,i,355,0,570,166);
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
  type('START   DEFAULTS',1118,684,20,gold);
  save(35,0,1010,650,270,70);
  clear();
  glass([[335,269],[894,242],[945,298],[914,449],[383,474],[323,404]],
        [322,241,626,234],()=>{},{color:gold});
  save(35,1,300,220,680,274);
  controllerSheet(clear,save);
  return {images,config:config.join('\n').trim()};
}
