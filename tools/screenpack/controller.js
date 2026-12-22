// Shared glass and lettering primitives from the selection screen. The menu
// draws the live command names, focus ring and picker over this sheet.
function controllerSheet(clear, save) {
  function row(x,y,focus) {
    ctx.save();
    ctx.translate(x,y);
    const shape=[[-150,-9],[-130,-24],[125,-25],[149,-14],[140,15],[112,24],[-135,22]];
    glass(shape,[-150,-25,300,50],()=>{
      poly([[-150,-25],[150,-25],[150,25],[-150,25]],gradient(-150,0,150,40,
        focus?'#a44516':'#103352','#071129','#215886'));
      poly([[-150,-25],[-49,-25],[-67,25],[-150,25]],focus?'#fca61b':'#276091');
      poly([[-51,-25],[-47,-25],[-65,25],[-69,25]],focus?gold:ice);
    },{color:focus?gold:null,depth:3,glint:focus?1:null,grid:true});
    ctx.restore();
  }
  clear();
  type('JOYSTICK',530,49,49,gold,249,-.035);
  type('CONFIG',784,42,49,'silver',216,-.035);
  star(ctx,900,18,10);
  for(let i=0;i<8;i++)for(const x of [165,1115])row(x,147+62*i,false);

  // Twin grips with a deep bevel and comic halftone shadows.
  const shell=new Path2D('M640 260 L799 244 Q875 236 904 338 Q930 440 941 536 Q942 602 892 606 Q860 610 837 573 L765 490 Q730 508 692 477 H588 Q550 508 515 490 L443 573 Q420 610 388 606 Q338 602 339 536 Q350 440 376 338 Q405 236 481 244 Z');
  for(const x of [462,818]){
    for(const y of [162,212]){
      ctx.save();ctx.translate(x,y);
      const path=new Path2D('M-54 20 L-50 -9 Q-45 -23 -23 -23 H29 Q48 -23 53 -9 L58 20 Z');
      paint(path,gradient(0,-23,0,20,ice,'#327598','#0b2243'),ink,6);
      type((x<640?'L':'R')+(y===162?'2':'1'),0,-3,19);
      ctx.restore();
    }
  }
  ctx.save();ctx.translate(0,10);paint(shell,ink,ink,12);ctx.restore();
  paint(shell,gradient(510,250,663,600,'#ecfeff','#4887aa','#103054','#060d24'),ink,14);
  paint(shell,null,ice,3);
  withClip(shell,()=>{
    for(const side of [1,-1]){
      ctx.save();
      if(side<0){ctx.translate(1280,0);ctx.scale(-1,1);}
      poly([[318,531],[374,389],[457,434],[516,464],[401,633],[318,616]],'#071632');
      dots(shell,335,392,143,218,7,'#76cfff55');
      poly([[331,525],[394,417],[406,423],[331,561]],blue);
      poly([[332,568],[410,423],[417,427],[339,580]],ice);
      poly([[420,221],[591,317],[561,477],[425,425]],'#163655');
      ctx.restore();
    }
    glassFilm(ctx,339,235,602,370);
  });
  glass([[574,273],[707,273],[695,335],[676,355],[601,355],[583,337]],
        [574,273,133,82],()=>{}, {depth:3, glint:0});
  type('M',642,310,30,gold);
  for(let i=-2;i<=2;i++) circle(640+i*11,374,2.7,ink);
  for(const x of [461,819]){
    circle(x,351,85,'#102541',ink,6);
    circle(x,351,80,gradient(x,272,x,430,'#080e20','#335a79'),'#79b4cb',2);
  }
  for(const [x,t] of [[551,'SELECT'],[729,'START']]){
    ctx.save();ctx.translate(x,309);
    paint(new Path2D('M-20 -13 H20 L24 -9 L18 12 H-21 L-24 9 Z'),'#152942',ink,4);
    type(t,0,-1,11,'silver',39);
    ctx.restore();
  }
  for(let n=0;n<4;n++){
    ctx.save();ctx.translate(461,351);ctx.rotate(n*Math.PI/2);
    poly([[-20,-61],[-15,-68],[15,-68],[20,-61],[20,-24],[0,-8],[-20,-24]],ink,ink,5);
    poly([[-19,-61],[-14,-66],[14,-66],[19,-61],[19,-28],[0,-14],[-19,-28]],
      gradient(-20,-60,19,-18,'#689cb8','#1d4360','#0a1632'),ice,1.4);
    poly([[0,-58],[10,-41],[-10,-41]],ice,ink,2);ctx.restore();
  }
  for(const [x,y,t,c] of [[819,303,'Y',gold],[771,351,'X',blue],[867,351,'B','#f65755'],[819,399,'A','#5af6ac']]){
    circle(x,y+4,28,ink,ink,4);
    circle(x,y,26,gradient(x,y-26,x,y+26,ice,c,c,ink),ink,3);
    circle(x,y,22,null,'#ffffff90',1.6);type(t,x+2,y,24);
  }
  for(const x of [550,730]){
    const y=455;
    circle(x,y,59,gradient(x,y-59,x,y+59,'#74a7c6','#183255'),ink,6);
    circle(x,y,49,ink,ice,2);
    circle(x,y,37,gradient(x-35,y-35,x+35,y+35,'#80bbd6','#214162','#091929'),ink,4);
    circle(x,y,31,'#132442','#5789aa',2);
    type(x<640?'L3':'R3',x+2,y,20);
  }
  star(ctx,401,276,14);star(ctx,774,412,9);
  // The engine fills in the active profile, including during assignment.
  const profile=[[451,650],[477,628],[829,628],[811,672],[783,686],[428,686]];
  glass(profile,[428,628,401,58],()=>{}, {depth:4,glint:1});
  arrow(479,657,-1,gold);arrow(789,657,1,blue);
  type('C',515,657,25,gold);type('Z',755,657,25,blue);
  save(36,0);
  clear();
  circle(39,39,32,null,ink,9);circle(39,39,32,null,gold,5);
  star(ctx,62,17,13);save(36,1,0,0,78,78);
  clear();row(160,34,true);save(36,2,0,0,320,68);
}
