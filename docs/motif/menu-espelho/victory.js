(() => {
  const {roster,query,arena}=scene;
  let side=query.get('winner')==='2'?1:0;
  let slot=Number(query.get('lead'));
  if(!Number.isInteger(slot)||slot<0||slot>=roster[side].length)slot=0;
  // Frases de exemplo, na mesma ordem dos retratos de elenco.js.
  const quotes=[
    ['Você viu o primeiro golpe.', 'O segundo foi por minha conta.'],
    ['Você lutou no meu ritmo.', 'Até quando achou que estava ganhando.'],
    ['Ouvi seu coração acelerar.', 'Foi aí que eu ataquei.'],
    ['Quando você viu minha sombra,', 'eu já estava do outro lado.'],
    ['Era pra eu desviar?', 'Achei que fosse aquecimento.'],
    ['Uma brecha. Um instante.', 'Foi tudo que eu precisei.'],
    ['Guarde esse último golpe.', 'Quero vê-lo de novo na revanche.'],
    ['Simulação concluída.', 'O resultado foi o mesmo nas 42 vezes.'],
    ['Um passo em falso...', 'e a pista ficou toda minha!'],
    ['Você tem força de sobra.', 'Agora aprenda a esperar.'],
    ['Pisca de novo.', 'Vamos ver se agora você acompanha!'],
    ['Eu avisei que ia pela direita.', 'Você é que não acreditou.'],
    ['Ainda ouço o eco do seu desafio.', 'Vai tentar outra vez?'],
    ['Eu já conhecia essa sequência.', 'Fui eu que ensinei ao seu mestre.'],
    ['Guarda esse sorriso pra foto.', 'A próxima rodada é por minha conta!'],
    ['Fim da transmissão.', 'Nos vemos do outro lado.']
  ];
  function change(index){
    slot=(index+roster[side].length)%roster[side].length;
    render();
  }
  function winner(t){
    side=t;change(0);
  }
  function rays(){
    ctx.save();ctx.translate(586,322);
    for(let i=0;i<46;i++){
      ctx.rotate(2*Math.PI/46);
      const r=133+(i*89)%297;
      poly([[63,-8],[r,0],[89,5]],i%2?'#fff5bfaa':colors[side],ink,1.2);
    }
    ctx.restore();
  }
  function champion(id,tint){
    const pts=[[4,197],[140,108],[524,58],[620,154],[555,306],[591,342],
      [441,551],[98,619],[25,550]];
    glass(pts,[1,54,622,576],()=>{
      // Desloca o rosto para o lado livre da pose em primeiro plano.
      atlas(id,-50,20,674,674);
      ctx.fillStyle=gradient(0,363,0,581,'#050d2600','#060e2ac2');
      ctx.fillRect(0,363,619,261);
      for(let i=0;i<18;i++){
        const y=169+i*23;
        poly([[0,y],[84+i*79%124,y-46],[0,y+14]],i%3===0?tint:ink);
      }
    },{color:tint,depth:8,glint:1});
    // Estilhaço do cenário, por trás da pose inteira do lutador.
    const strip=[[282,445],[697,350],[856,479],[768,598],[399,652],[233,584]];
    glass(strip,[229,349,634,313],()=>{
      scene.stage(229,349,634,313);
      ctx.fillStyle=gradient(0,382,0,651,'#17254812','#051433bf');
      ctx.fillRect(229,349,634,313);
    },{depth:6,glint:3});
    ctx.save();
    ctx.translate(536,604);ctx.scale(1,.17);
    const shade=ctx.createRadialGradient(0,0,3,0,0,192);
    shade.addColorStop(0,'#050a1de0');shade.addColorStop(1,'#05113000');
    circle(0,0,192,shade);ctx.restore();
    atlas(id,365,235,394,394,false,true);
    scene.label(names[id],252,552,63,tint,319,-.12);
  }
  function headline(tint){
    ctx.save();ctx.translate(910,140);ctx.rotate(-.09);
    poly([[-329,-6],[-171,-62],[360,-46],[225,-4],[352,-13],[243,39],[-351,72],[-275,40]],ink,ink,5);
    poly([[-326,70],[-126,48],[303,27],[184,53],[-242,70]],'#f43e1c');
    poly([[-264,71],[262,42],[-13,72],[-157,67]],gold);
    poly([[-289,-28],[-100,-76],[313,-59],[-180,-42]],tint);
    type('VICTORY',0,-6,109,gold,566);
    star(ctx,270,-64,15);star(ctx,-250,43,12);
    ctx.restore();
    scene.label('PLAYER '+(side+1),925,238,31,tint,262,-.061);
  }
  function quote(id){
    const panel=loop([[723,302],[791,288],[1182,277],[1247,323],[1218,426],
      [1113,442],[815,436],[689,472],[747,412],[696,379]]);
    ctx.save();ctx.translate(0,7);paint(panel,ink,ink,8);ctx.restore();
    paint(panel,gradient(0,277,34,457,'#fcfffa','#f5f7f8','#b0d4ec'),ink,7);
    withClip(panel,()=>{
      dots(loop([[1005,450],[1260,360],[1260,456]]),1000,360,268,100,6,'#2d6b9844');
      dots(loop([[672,269],[944,276],[674,356]]),665,271,300,91,6,'#2a669331');
    });
    ctx.save();ctx.translate(975,362);ctx.rotate(-.025);
    ctx.fillStyle=ink;ctx.textAlign='center';ctx.textBaseline='middle';
    ctx.font='italic 900 28px "Arial",sans-serif';
    quotes[id].forEach((s,i)=>ctx.fillText(s,0,i*38-18,449));
    ctx.restore();
  }
  function lineup(){
    const team=roster[side];
    if(team.length===1){
      scene.label(arenas[arena],959,550,30,colors[side],330,-.055);
      type('STAGE',960,505,18,gold);
      return;
    }
    const d=team.length===4?132:159;
    team.forEach((id,i)=>{
      const x=965+d*(i-(team.length-1)/2);
      scene.teammate(id,x,548-(i%2)*7,d-7,145,0,i===slot,()=>change(i),colors[side]);
    });
  }
  function render(){
    const focus=document.activeElement?.getAttribute('aria-label');
    scene.actions.replaceChildren();
    scene.base();rays();
    const id=roster[side][slot],tint=colors[side];
    champion(id,tint);headline(tint);quote(id);lineup();
    scene.button('Menu',0,0,249,86,()=>location.assign('index.html'));
    scene.corner(false,'SELECT',scene.back);
    scene.corner(true,'REMATCH',scene.rematch);
    for(let i=0;i<2;i++){
      const x=590+100*i;
      poly([[x-40,658],[x+47,652],[x+34,706],[x-55,709]],i===side?'#284771':ink,i===side?colors[i]:'#557a99',3);
      type('P'+(i+1),x,680,24,i===side?colors[i]:'silver');
      scene.button('Vitória P'+(i+1),x-49,648,97,72,()=>winner(i)).setAttribute('aria-pressed',i===side);
    }
    scene.live.textContent='Vitória P'+(side+1)+' · '+names[id]+' · '+quotes[id].join(' ');
    if(focus)Array.from(scene.actions.children).find(b=>b.getAttribute('aria-label')===focus)?.focus({preventScroll:true});
  }
  function animate(ms){
    fx.clearRect(0,0,1280,720);
    if(!reduce.matches){
      sweep(fx,ms,panes);
      scene.splinters(ms,true);
      star(fx,1172,54,11+7*Math.cos(ms*.005));
      star(fx,204,100,8+6*Math.sin(ms*.004));
    }
    requestAnimationFrame(animate);
  }
  scene.ready(()=>{
    render();
    if(!reduce.matches)document.querySelector('#screen').animate(
      [{opacity:.12,transform:'translateX(-6%)'},{opacity:1,transform:'translateX(0)'}],{duration:260,easing:'ease-out'});
    requestAnimationFrame(animate);
  },key=>{
    if(key==='Enter'||key===' ')scene.rematch();
    else if(key==='1'||key==='2')winner(+key-1);
    else if(key==='ArrowLeft'||key==='ArrowRight')change(slot+(key==='ArrowLeft'?-1:1));
    else return false;
    return true;
  });
})();
