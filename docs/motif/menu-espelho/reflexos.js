// A película e a faixa especular usam a mesma inclinação no menu e na seleção.
function loop(points) {
  const path = new Path2D();
  for(const [x,y] of points) path.lineTo(x,y);
  path.closePath();
  return path;
}
function star(c,x,y,r,angle=-.22) {
  c.save(); c.translate(x,y); c.rotate(angle);
  c.fillStyle = '#f4ffff';
  c.fill(loop([[-r,0],[-.13*r,-.12*r],[0,-1.45*r],[r*.11,-r*.13],[r,0],[r*.1,r*.1],[0,1.45*r],[-r*.11,r*.12]]));
  c.restore();
}
function glassFilm(c,x,y,w,h,grid=false) {
  const tint=c.createLinearGradient(x,y,x+w*.35,y+h);
  ['#8edcff44','#2269a006','#03183c27','#48c4fe55'].forEach((color,i)=>tint.addColorStop(i/3,color));
  c.fillStyle=tint;
  c.fillRect(x,y,w,h);
  function polygon(points,color) {
    c.fillStyle=color;
    c.fill(loop(points));
  }
  const stripe = (start,width,alpha) => {
    const l=x+w*start;
    polygon([[l,y],[l+w*width,y],[l+w*width-h*.64,y+h],[l-h*.64,y+h]],alpha);
  };
  stripe(.32,.19,'#ebffff30');stripe(.53,.028,'#ffffff90');
  stripe(.59,.011,'#ffffff54');stripe(1,.08,'#b4eaff26');
  if(!grid) {
    polygon([[x,y+h],[x+w,y+.71*h],[x+w,y+h]],'#00244e32');
    polygon([[x+w*.7,y+h],[x+w,y+.35*h],[x+w,y+h]],'#dcfcff22');
  }
}
function sweep(c,ms,panes) {
  const x=(ms%6400)*.47-200;
  if(x<1780) {
    const glare=c.createLinearGradient(x,0,x+95,60);
    for(const [at,col] of [[0,'#ffffff00'],[.6,'#c9faff23'],[.7,'#fff4'],[.72,'#ffffff00'],[.8,'#e5ffff32'],[1,'#ffffff00']])
      glare.addColorStop(at,col);
    c.fillStyle=glare;
    for(const path of panes) c.fill(path);
  }
}
