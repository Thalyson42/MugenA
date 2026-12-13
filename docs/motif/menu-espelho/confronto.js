// Peças do espelho comuns à apresentação da luta e ao resultado.
const scene=(()=>{
  const actions=document.querySelector('#actions');
  const live=document.querySelector('output');
  const query=new URLSearchParams(location.search);
  const arena=matchPreview.arena();
  const match=/^[1-9]\d?$/.test(query.get('match'))?Number(query.get('match')):1;
  const roster=matchPreview.teams(3);
  const back=()=>location.assign(matchPreview.selection(roster,arena));
  const rematch=()=>location.assign(matchPreview.route('versus',roster,arena,{auto:1,match:match%99+1}));
  function button(name,x,y,w,h,action){
    const b=document.createElement('button');
    b.type='button';b.setAttribute('aria-label',name);
    Object.assign(b.style,{left:x/12.8+'%',top:y/7.2+'%',width:w/12.8+'%',height:h/7.2+'%'});
    b.onclick=action;
    actions.append(b);
    return b;
  }
  const ease=t=>1-(1-Math.min(1,Math.max(0,t)))**3;
  let background;
  function base(){
    ctx.clearRect(0,0,1280,720);
    if(!background){
      backdrop(art.mugena);
      background=document.createElement('canvas');
      background.width=ctx.canvas.width;background.height=ctx.canvas.height;
      background.getContext('2d').drawImage(ctx.canvas,0,0);
    }else ctx.drawImage(background,0,0,1280,720);
    panes=[];sparkles=[];
  }
  function corner(right,word,action){
    ctx.save();
    if(right){ctx.translate(1280,0);ctx.scale(-1,1);}
    poly([[0,650],[220,664],[190,716],[0,720]],ink,ink,5);
    poly([[0,657],[208,668],[186,708],[0,720]],right?'#ae421d':'#254672');
    poly([[0,657],[208,668],[0,663]],right?gold:ice);
    poly([[39,669],[17,686],[39,702],[34,686]],right?ice:gold,ink,3);
    ctx.restore();
    type(word,right?1155:117,685,22,'silver',144,right?-.03:.03);
    if(action)button(word,right?1060:0,650,220,70,action);
  }
  function label(text,x,y,size,color,limit,angle=-.055){
    const w=Math.min(limit,text.length*size*.76)+size*1.55;
    ctx.save();ctx.translate(x,y);ctx.rotate(angle);
    const h=size*.72;
    poly([[-w*.58,h*.8],[-w*.38,-h],[w*.55,-h*.88],[w*.44,.92*h],[-w*.4,h]],ink,ink,4);
    poly([[-w*.52,h*.63],[w*.48,h*.41],[w*.4,h*.92],[-w*.35,h*1.08]],color);
    type(text,0,-size*.1,size,'silver',limit);
    ctx.restore();
  }
  function teammate(id,x,y,w,h,side,highlight=false,select=null,tint=colors[side]){
    const dir=side?-1:1;
    const pts=[[-.49,-.34],[-.22,-.5],[.5,-.43],[.4,.34],[.02,.5],[-.44,.34]]
      .map(([a,b])=>[x+a*w*dir,y+b*h]);
    const d=Math.max(w,h);
    glass(pts,[x-w/2,y-h/2,w,h],()=>{
      atlas(id,x-d/2,y-d/2,d,d,!!side);
    },{color:highlight?tint:null,glint:highlight?1:null,grid:true,depth:4});
    label(names[id],x,y+h*.39,Math.min(23,w*.16),tint,w*.78,-dir*.058);
    if(select)button(names[id],x-w/2,y-h/2,w,h+10,select);
  }
  function stage(x,y,w,h){
    // A prancha contém quatro panoramas. Cortar as bordas preserva a proporção.
    const sourceW=Math.min(1244,290*w/h);
    ctx.drawImage(art.arenas,(1254-sourceW)/2,arena*313.5+8,sourceW,290,x,y,w,h);
  }
  function splinters(ms,celebrate){
    if(reduce.matches)return;
    for(let i=1;i<=42;i++){
      const t=(i*.618+ms/(celebrate?3600:2250))%1;
      const angle=i*2.4;
      const radius=155+610*t;
      const x=celebrate?(i*413%1290)+Math.sin(i+5*t)*41:640+Math.cos(angle)*radius;
      const y=celebrate?820*t-55:320+Math.sin(angle)*radius*.62;
      const w=4+i%11;
      fx.save();fx.translate(x,y);fx.rotate(i+t*5);
      fx.scale(.22+.78*Math.cos(8*t+i),1);
      fx.globalAlpha=Math.sin(t*Math.PI)*.86;
      fx.fillStyle=celebrate&&i%3!==0?'#ffd34d':'#8cdeff';
      fx.fill(loop([[-w,0],[w,-w*.43],[w*.28,w*.7]]));
      fx.fillStyle=ice;fx.fill(loop([[-w,0],[w,-w*.43],[w*.25,0]]));fx.restore();
    }
  }
  function ready(draw,onKey){
    loadArt(['mugena','retratos','poses','arenas']).then(()=>{
      document.querySelector('#selection').hidden=false;
      document.addEventListener('keydown',e=>{
        if(e.altKey||e.metaKey||e.ctrlKey||e.repeat)return;
        if((e.key==='Enter'||e.key===' ')&&e.target.matches('button'))return;
        if(e.key==='Escape'||e.key==='Backspace')back();
        else if(!onKey(e.key))return;
        e.preventDefault();
      });
      draw();
    }).catch(error=>{
      document.querySelector('#selection').hidden=false;
      live.className='';live.style.color='white';
      live.textContent='Não foi possível abrir a prévia. Extraia todos os arquivos da pasta.';
      console.error(error);
    });
  }
  return {actions,live,query,arena,match,roster,back,rematch,button,ease,base,corner,label,teammate,stage,splinters,ready};
})();
