// The native UI draws live SFF portraits and values between these layers.
async () => {
  await loadArt(['mugena','options-game','options-team-left','options-team-right']);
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
  function pane(id, points, grid=false, label=null, offsetY=0) {
    const xx=points.map(p=>p[0]), yy=points.map(p=>p[1]);
    const x=Math.floor(Math.min(...xx)), y=Math.floor(Math.min(...yy));
    const w=Math.ceil(Math.max(...xx))-x, h=Math.ceil(Math.max(...yy))-y;
    const bounds=[x-14,y-14,w+28,h+28];
    const list=points.flatMap(([u,v])=>[Math.round(u-x),Math.round(v-y)]);
    config.push('', '[Pane '+id+']', 'box = '+[x,y+offsetY,w,h], 'mask = '+list);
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
  // Independent anchors for Fit device. Keep the original layer for older builds.
  clear();backdrop(art.mugena,false,'mirror');save(1,2);
  clear();backdrop(art.mugena,false,'corners');
  save(1,3,0,0,380,280);
  save(1,4,900,440,380,280);
  clear();
  header(false);
  save(1,1);
  // Only the modal stage picker needs the arrows and the dimming layer.
  clear();
  arrow(370,360,-1,gold);arrow(910,360,1,gold);
  save(15,0,340,330,600,60);
  clear();
  ctx.fillStyle=ink;ctx.fillRect(0,0,64,64);
  save(15,1,0,0,64,64);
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
  for(let i=0;i<16;i++){tile(i);pane(20+i,polygon.map(([x,y])=>[x,y+54]),true,null,-35);}
  stage();
  const stageShape=polygon;
  glass=original;
  pane(100,stageShape.map(([x,y])=>[x,y-255]));
  // The horizontal player grids use the same shard size as the solo grid.
  function grid(first,y,rows,offsetY) {
    const joint=(a,b)=>[424+a*54+(b%2?5:-4),y+b*54+(a%2?5:-4)];
    for(let r=0;r<rows;r++)for(let c=0;c<8;c++){
      const pts=[joint(c,r),joint(c+1,r),joint(c+1,r+1),joint(c,r+1)];
      const mx=424+(c+.5)*54,my=y+(r+.5)*54;
      pane(first+r*8+c,pts.map(([a,b])=>[mx+(a-mx)*.90,my+(b-my)*.90]),true,null,offsetY);
    }
  }
  // Shift the layout only, keeping the baked glass and portrait masks intact.
  grid(36,162,8,-35);
  grid(101,184,3,-46);
  grid(125,371,3,-46);

  function pageButton(x,letter,color) {
    circle(x,27,21,ink,ink,3);
    circle(x,24,19,gradient(0,5,0,43,ice,color,ink),ink,2);
    circle(x,24,15,gradient(0,9,0,38,'#375775','#0b1831','#152e47'),ink,1.5);
    type(letter,x+3,23,18,color,20);
    star(ctx,x-11,10,4);
  }
  for(let t=0;t<2;t++) {
    clear();
    const color=colors[t];
    arrow(18,24,-1,color);
    pageButton(55,'C',color);
    pageButton(385,'Z',color);
    arrow(422,24,1,color);
    save(16,t,0,0,440,52);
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
    ui.row(i<2?{name:'',key:'difficulty',values:[1,4,8],format:()=>''}:{name:''},i%2,337);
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
  clear();
  glass([[4,15],[20,4],[234,4],[252,14],[243,41],[230,49],[16,49],[4,40]],
        [4,4,248,45],()=>{},{color:ice,depth:4});
  poly([[130,12],[133,12],[125,41],[122,41]],'#b5eaff77');
  for (const [x, letter, color] of [[27,'A',gold],[155,'B',blue]]) {
    ctx.save();
    ctx.translate(x,25);
    ctx.scale(.72,.72);
    ctx.translate(0,-24);
    pageButton(0,letter,color);
    ctx.restore();
  }
  type('CONFIRM',87,25,17,'silver',78);
  type('CANCEL',212,25,17,'silver',72);
  save(35,2,0,0,256,56);
  controllerSheet(clear,save);
  // Lobby panes are drawn with runtime alpha over the scrolling title art.
  // Each team has its own bevel and header, sharing the character-select colors.
  for (const [id,w,h,tone] of [[0,290,392,ice],[1,406,392,gold],[2,406,392,blue],[3,304,86,ice]]) {
    clear();
    const edge=id===3?13:23;
    const pts=[[9,edge+4],[edge+12,9],[w-edge-8,6],[w-8,edge],
               [w-12,h-edge],[w-edge-8,h-12],[edge,h-9],[7,h-edge-4]];
    glass(pts,[6,6,w-12,h-12],()=>{
      ctx.fillStyle=gradient(0,0,w,h,'#07112b','#123756','#07132c');
      ctx.fillRect(0,0,w,h);
      if (id!==3) {
        poly([[0,0],[w,0],[w,59],[0,64]],gradient(0,0,w,48,'#081226','#194161','#09142a'));
        poly([[0,59],[w,57],[w,59],[w*.22,63]],tone);
        for(let k=0;k<3;k++){
          const x=w-78+15*k;
          poly([[x,26],[x+9,26],[x+1,44],[x-8,44]],tone);
        }
        dots(loop([[0,0],[w*.45,0],[0,135]]),0,0,w*.45,135,6,'#061228a0');
      }
    },{color:tone,depth:4,glint:1});
    if(id!==3)poly([[14,66],[w-16,63],[w-20,h-25],[26,h-19],[15,h-33]],'#05132988');
    save(37,id,0,0,w,h);
    // Separate focus rim keeps the glass translucent on every panel.
    clear();
    paint(loop(pts),null,ink,9);
    paint(loop(pts),null,gold,5);
    star(ctx,...pts[1],9);
    save(37,6+id,0,0,w,h);
  }
  for (let active=0;active<2;active++) {
    clear();
    const tone=active?gold:ice;
    glass([[7,45],[26,10],[90,7],[108,38],[86,80],[29,80]],
          [7,7,101,73],()=>{},{color:tone,depth:4});
    for(let i=0;i<2;i++){
      ctx.save();if(i){ctx.translate(114,88);ctx.rotate(Math.PI);}
      poly([[28,32],[65,32],[65,21],[85,36],[65,48],[65,41],[28,41]],tone,ink,2);
      ctx.restore();
    }
    save(37,4+active,0,0,116,92);
  }

  return {images,config:config.join('\n').trim()};
}
