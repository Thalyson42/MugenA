(() => {
  const {roster,arena,match,query,ease}=scene;
  let manual=query.get('auto')!=='1';
  let start,done=false,previous=-1;
  function go(){
    if(done)return;
    done=true;
    location.assign(matchPreview.route('fight',roster,arena,{match}));
  }
  function clash(t){
    ctx.save();ctx.translate(640,294);ctx.rotate(-.13);
    for(let i=0;i<42;i++){
      ctx.save();ctx.rotate(i*2.4);
      const r=96+(i*71%118);
      poly([[44,9],[r,0],[64,-10]],i%3===0?'#e84222':i%3===1?'#fff4b2':gold,ink,1);
      ctx.restore();
    }
    const bolt=[[127,-213],[-47,-43],[0,-53],[-143,161],[-18,74],[-71,212],[85,-8],[33,9]];
    poly(bolt,ice,ink,10);poly(bolt,'#fffacc',gold,4);
    const vs=new Path2D('M-148 -68L-71 -83L-85 -55L-79 26L6 -90L55 -91L-89 86L-114 78L-129 -45Z M45 -67L129 -64L146 -47L119 -18L76 -20L66 -11L117 14L106 52L48 91L-52 77L-14 41L41 48L63 35L6 11L8 -18Z');
    const k=.73+.27*t;
    ctx.scale(k,k);
    ctx.save();ctx.translate(-6,11);paint(vs,'#b6221b',ink,14);ctx.restore();
    paint(vs,gradient(0,-80,0,89,'#ffffc6','#ffea65',[.48,'#ffb90e'],[.49,'#ff6210'],'#df201b'),ink,10);
    paint(vs,null,'#fff7ae',2);
    withClip(vs,()=>{
      for(let j=-180;j<190;j+=43)poly([[j,90],[j+108,-94],[j+131,-94],[j+7,90]],'#ffffff55');
    });
    star(ctx,115,-64,19);star(ctx,-92,84,10);
    ctx.restore();
  }
  function sidePanel(side,t){
    const squad=roster[side],color=colors[side],solo=squad.length===1;
    const bottom=solo?514:428;
    const shift=(1-t)*540;
    const flip=x=>side?1280-x+shift:x-shift;
    const pts=[[17,134],[160,93],[515,72],[577,160],[514,262],[552,307],
      [475,bottom-35],[123,bottom+18],[40,bottom-20]].map(([x,y])=>[flip(x),y]);
    const boxX=side?flip(583):flip(12);
    glass(pts,[boxX,68,571,bottom-40],()=>{
      const w=562;
      atlas(squad[0],boxX+4,solo?23:-3,w,w,!!side);
      ctx.fillStyle=gradient(0,bottom-136,0,bottom+20,'#091a3900','#060924df');
      ctx.fillRect(boxX,bottom-136,571,164);
      for(let i=0;i<14;i++){
        const y=111+i*24;
        poly([[flip(8),y],[flip(65+i*73%103),y-19],[flip(7),y+13]],i%3===0?color:'#13122ec9');
      }
    },{color,depth:8,glint:1});
    const cx=flip(119);
    poly([[cx-57,86],[cx+60,79],[cx+45,131],[cx-65,139]],ink,color,3);
    type('P'+(side+1),cx,106,34,color,85,-.07);
    scene.label(names[squad[0]],flip(264),bottom-17,55,color,310,side?.075:-.075);
    for(let i=1;i<squad.length;i++){
      const n=squad.length-1,small=n===3;
      const x=flip(254+(i-1-(n-1)*.5)*(small?149:182));
      scene.teammate(squad[i],x,535-(i-1)*8,small?147:176,small?142:161,side);
    }
  }
  function board(time){
    scene.base();
    const t=reduce.matches?1:ease(time/540);
    for(let i=0;i<2;i++)sidePanel(i,t);
    const vs=reduce.matches?1:ease((time-280)/380);
    if(vs)clash(vs);
    scene.label('MATCH '+String(match).padStart(2,'0'),640,42,32,gold,220,-.035);
    const p=[[477,486],[561,459],[749,466],[816,501],[792,581],[735,602],[502,592],[454,547]];
    glass(p,[454,459,362,144],()=>scene.stage(454,459,362,144),{depth:5,glint:0});
    type('STAGE',640,462,18,gold);
    scene.label(arenas[arena],640,592,25,blue,268,-.03);
  }
  function footer(ready){
    const changed=previous<0||ready&&previous!==32;
    if(changed)scene.actions.replaceChildren();
    if(changed)scene.button('Menu',0,0,250,80,()=>location.assign('index.html'));
    scene.corner(false,'BACK',changed?scene.back:null);
    if(ready)scene.corner(true,'FIGHT',changed?go:null);
    if(!changed)return;
    scene.button(ready?'Entrar na luta':'Pular apresentação',370,95,540,535,go);
    scene.live.textContent=roster.map(ids=>ids.map(id=>names[id]).join(', ')).join(' contra ')+
      ' · '+arenas[arena]+(ready?' · Pronto':' · Carregando');
  }
  function progress(ratio){
    poly([[295,670],[323,648],[980,648],[952,683],[315,683]],ink,'#bdeaff',2);
    for(let i=0;i<32;i++){
      const x=319+i*20;
      poly([[x+9,654],[x+27,654],[x+17,677],[x,677]],i<ratio*32?
        gradient(0,654,0,677,ice,[.4,gold],'#ee5117'):'#14284a');
    }
    const ready=ratio===1;
    type(ready?'READY':'LOADING',640,640,23,ready?gold:'silver',157,-.025);
  }
  function tick(now){
    if(done)return;
    if(start===undefined)start=now;
    const ms=now-start;
    const ratio=reduce.matches?1:Math.min(1,ms/2750);
    const step=Math.floor(ratio*32);
    if(previous<0||(!reduce.matches&&ms<720)||step!==previous){
      // A imagem estática fica no canvas principal. O brilho usa a camada superior.
      board(ms);
      progress(step/32);
      footer(step===32);
      previous=step;
    }
    if(!manual&&ms>=4800){go();return;}
    fx.clearRect(0,0,1280,720);
    if(!reduce.matches){
      sweep(fx,ms,panes);
      scene.splinters(ms,false);
      star(fx,761,214,10+6*Math.sin(ms*.007));
      if(ratio<1)star(fx,326+630*ratio,668,10);
    }else if(manual)return;
    requestAnimationFrame(tick);
  }
  // Ao restaurar a página pelo histórico, aguarde a confirmação do jogador.
  window.addEventListener('pageshow',event=>{
    if(event.persisted&&done){
      done=false;previous=-1;start=undefined;manual=true;
      requestAnimationFrame(tick);
    }
  });
  scene.ready(()=>requestAnimationFrame(tick),key=>{
    if(key==='Enter'||key===' ')go();
    else if(/^[1-4]$/.test(key)){
      const teams=[0,1].map(i=>matchPreview.lineup(i).slice(0,+key));
      location.replace(matchPreview.route('versus',teams,arena,{match}));
    }else return false;
    return true;
  });
})();
