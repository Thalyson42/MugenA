const names = ['KAI','NAYA','JAGUAR','AYAME','BRONX','FREYA','REN','ATLAS',
  'MEI','GOU','JET','AXEL','ONI','REX','SOL','ZERO'];
const arenas = ['SUNSET SHRINE','NEON CITY','LOST FALLS','SKY TEMPLE'];
const art = {};
const preset = [[0,1,2,9],[3,5,7,14]];
async function loadArt(files) {
  await Promise.all(files.map(async name=>{
    const img = new Image();
    img.src = name+'.webp';
    await img.decode();
    art[name]=img;
  }));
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
