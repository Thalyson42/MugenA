// Ilustrações dos seis cacos. As coordenadas locais usam uma janela de 320 × 164.
const optionArt = (() => {
  function shape(path,fill,line=ink,w=4) {
    paint(new Path2D(path),fill,line,w);
  }
  function line(path,color,w=3) {shape(path,null,color,w);}
  function burst(a,b,x,y) {
    ctx.fillStyle=gradient(0,0,60,165,a,b);
    ctx.fillRect(-6,-6,335,180);
    dots(loop([[0,0],[310,0],[50,164]]),0,0,320,164,6,'#07133153');
    ctx.save();ctx.translate(x,y);
    for(let i=0;i<42;i++){
      ctx.rotate(Math.PI/21);
      const r=47+(i*37%52);
      poly([[r,0],[310,-2],[310,i%3?11:18]],i%2?'#0a112f55':'#fff6dc53');
    }
    ctx.restore();
  }
  function portrait(image,x,y,width,flip=false){
    ctx.save();
    ctx.translate(flip?x+width:x,y);
    if(flip)ctx.scale(-1,1);
    ctx.drawImage(image,0,0,width,width*image.naturalHeight/image.naturalWidth);
    ctx.restore();
  }
  function game(){
    portrait(art['options-game'],-16,-20,352);
  }
  function team(){
    burst('#c6352d','#202e66',154,82);
    withClip(loop([[0,0],[183,0],[128,164],[0,164]]),()=>{
      portrait(art['options-team-left'],-8,-12,194);
    });
    withClip(loop([[183,0],[320,0],[320,164],[128,164]]),()=>{
      portrait(art['options-team-right'],115,-15,208,true);
    });
    poly([[179,-2],[188,0],[164,67],[174,63],[125,174],[146,82],[136,85]],ice,ink,3);
  }
  function sound(){
    burst('#be5aec','#3e138b',157,78);
    ctx.save();ctx.translate(143,75);ctx.rotate(-.23);
    for(const [r,c] of [[74,ink],[69,'#9ea6cc'],[63,'#243156'],[55,'#060c26'],[49,'#413074'],[45,'#100f29'],[38,'#7861ca'],[28,'#140e23'],[23,'#eb3474']]){
      circle(0,0,r,c,ink,2);
    }
    shape('M-63 -19Q-33 -81 30 -55L-7 -56L-34 -43Z M-19 0Q-12 -22 8 -17L-4 -10Z',ice,null);
    shape('M-20 9Q12 12 21 -5Q12 34 -20 9','#891145',null);
    for(let i=0;i<8;i++){ctx.rotate(Math.PI/4);circle(0,59,2.6,ice);}
    ctx.restore();
    shape('M210 44L268 21L268 77Q255 100 238 86Q233 71 256 69L256 46L222 59L222 95Q202 116 191 100Q186 86 210 82Z','#ffdc56');
    line('M215 48L262 30',ice);
    shape('M85 24L95 22L81 70Q65 87 54 72Q52 59 73 59Z',ice);
  }
  function input(){
    burst('#24e1f2','#123591',129,89);
    shape('M36 109L179 61L284 90L278 120L125 169L36 143Z','#121635');
    shape('M36 109L183 57L284 89L132 140Z','#deedf2');
    shape('M51 109L184 64L264 89L132 132Z','#486aa2',null);
    line('M142 145L264 104 M142 152L258 114','#318bd9');
    shape('M77 93Q108 70 139 90Q147 103 109 109Q80 112 77 93Z','#222643');
    shape('M104 97L92 41L110 41L118 95Z','#7183a7');
    line('M108 91L102 55',ice,5);
    circle(98,43,35,'#950932',ink,5);
    circle(95,36,28,'#f62538');
    shape('M68 41Q78 1 111 16L89 22Z','#ff9073',null);
    ctx.save();ctx.translate(88,25);ctx.rotate(-.55);ctx.scale(2,1);circle(0,0,5,ice);ctx.restore();
    for(const [x,y,c] of [[162,85,gold],[199,76,'#ff414c'],[195,105,blue],[232,95,'#5af6ae']]){
      ctx.save();ctx.translate(x,y);ctx.scale(1,.58);
      circle(0,7,18,ink);circle(0,-2,16,c,ink,3);circle(-4,-8,5,ice);ctx.restore();
    }
  }
  function video(){
    burst('#37dbb7','#03436b',158,89);
    ctx.save();ctx.translate(155,74);ctx.rotate(-.1);
    shape('M-107 -39L-88 -61L92 -61L110 -36L109 60L-79 71L-105 53Z','#21304e');
    shape('M-104 -47L83 -48L89 68L-104 63Z','#697da3');
    shape('M-99 -39L55 -40L59 58L-97 56Z',ink);
    const screen=new Path2D('M-83 -32Q-29 -37 42 -32Q51 8 43 47Q-24 53 -85 45Q-93 3 -83 -32Z');
    withClip(screen,()=>{
      ctx.drawImage(art.arenas,337,5,564,282,-90,-36,143,91);
      for(let i=-35;i<54;i+=4) ctx.fillRect(-91,i,145,1);
      poly([[-100,35],[-5,-43],[-58,-43],[-100,-9]],'#ffffff55');
    });
    paint(screen,null,ice,2);
    for(const y of [-18,12]){circle(71,y,10,ink);line('M66 '+(y+5)+'l9 -10',ice,3);}
    circle(73,42,4,'#92ff38');line('M-88 -54L82 -54',ice,2);
    ctx.restore();
  }
  function gear(x,y,r,light,dark){
    ctx.save();ctx.translate(x,y);ctx.rotate(-.26);
    const points=Array.from({length:40},(_,i)=>{
      const a=i*Math.PI/20, d=i%4<2?r:r*.78;
      return [Math.cos(a)*d,Math.sin(a)*d];
    });
    ctx.save();ctx.translate(5,8);poly(points,dark,ink,6);ctx.restore();
    poly(points,gradient(0,-r,0,r,light,[.39,ice],[.4,light],[.73,dark],light),ink,4);
    circle(0,0,r*.61,dark,ink,3);circle(0,0,r*.54,light,ice,2);
    circle(0,0,r*.35,'#14182d',ink,4);
    shape('M-17 -7Q-2 -25 16 -9L4 -10Z',dark,null);
    for(let i=0;i<5;i++){ctx.rotate(Math.PI*.4);circle(0,r*.45,r*.048,ink);}
    ctx.restore();
  }
  function system(){
    burst('#327cde','#202349',150,65);
    gear(210,56,50,gold,'#9b401e');
    gear(111,82,73,'#c3e6ff','#46588c');
    star(ctx,57,43,11);
  }
  return [game,team,sound,input,video,system];
})();
