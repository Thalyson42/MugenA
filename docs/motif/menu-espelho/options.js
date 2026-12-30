// Prévia do Options. As faixas de valores seguem src/title.c e src/config.c.
// O armazenamento é exclusivo do navegador e não acessa os arquivos do jogo.
const optionsView = (() => {
  const view=document.querySelector('#selection');
  const buttons=document.querySelector('#actions');
  const output=document.querySelector('output');
  const storage='mugena.options.preview.v1';
  const range=(start,end,step=1)=>Array.from({length:1+(end-start)/step},(_,i)=>start+step*i);
  const pct=n=>n+'%';
  const vol=n=>n===-1?'OFF':n===101?'MAX':String(n);
  const volumes=range(-1,101);
  const setting=(name,key,values,initial,format=String)=>({name,key,values,initial,format});
  const link=(name,page)=>({name,page});
  const sections=['GAME','TEAM','SOUND','INPUT','VIDEO','SYSTEM'];
  const screens={
    GAME:[
      setting('DIFFICULTY','difficulty',range(1,8),4,n=>(n<3?'EASY ':n>5?'HARD ':'MEDIUM ')+n),
      setting('LIFE','life',range(30,300,10),100,pct),
      setting('TIME LIMIT','time',[20,40,60,80,99,-1],99,n=>n<0?'NONE':String(n)),
      setting('GAME SPEED','speed',range(-9,9),0,n=>n===0?'NORMAL':n<0?'SLOW '+(-n):'FAST '+n),
      setting('WIN ROUNDS','winRounds',range(0,9),0,n=>n?String(n):'DEFAULT'),
      setting('VS SCREEN LOADING','vsLoading',['OFF','ON'],'ON'),
      setting('TURNS LOADING','turnsLoading',['OFF','ON'],'ON')
    ],
    TEAM:[
      setting('SINGLE VS SIMUL','advantage',range(100,300,10),200,pct),
      setting('IF PLAYER KO','ko',['TEAM LOSES','AI FIGHTS ON'],'TEAM LOSES'),
      setting('WIN ROUNDS SIMUL','winSimul',range(0,9),0,n=>n?String(n):'AUTO'),
      setting('WIN ROUNDS TURNS','winTurns',range(0,9),0,n=>n?String(n):'AUTO')
    ],
    SOUND:[
      setting('MASTER','master',volumes,80,vol),
      setting('WAVE SFX','sfx',volumes,80,vol),
      setting('BGM','bgm',volumes,70,vol),
      setting('AUDIO DUCKING','ducking',['OFF', ...Array.from({length:20}, (_,i) => (i+1)*5+'%')],'OFF'),
      setting('STEREO EFFECTS','stereo',['OFF','ON'],'ON'),
      setting('PANNING RANGE','panning',range(20,320,20),160)
    ],
    INPUT:[link('KEY CONFIG','KEYS'),
      link('JOYSTICK CONFIG','GAMEPAD'),link('TOUCH CONFIG','TOUCH')],
    VIDEO:[setting('RENDERER','renderer',['SYSTEM','GLES','VULKAN'],'SYSTEM'),
      setting('RESOLUTION','resolution',['960X540','1280X720','1600X900'],'1280X720'),
      setting('MSAA','msaa',['OFF','2X','4X','8X'],'OFF'),
      setting('SHADERS','shaders',['OFF','ON'],'ON'),
      setting('VSYNC','vsync',['OFF','ON'],'ON')],
    SYSTEM:[link('GAME FOLDER','FOLDER'),link('ABOUT','ABOUT')],
    TOUCH:[setting('SIZE','size',range(60,160,5),100,pct),setting('OPACITY','opacity',range(30,250,5),100,pct),
      setting('PLAYER','touchPlayer',['P1','P2'],'P1')],
    KEYS:[],GAMEPAD:[]
  };
  const bindings=['UP','DOWN','LEFT','RIGHT','A','B','C','X','Y','Z','START'];
  const codes=['UP','DOWN','LEFT','RIGHT','Z','X','C','A','S','D','ENTER'];
  const defaults={};
  for(const fields of Object.values(screens)){
    for(const row of fields)if(row.key)defaults[row.key]=row.initial;
  }
  for(const [i,action] of bindings.entries()){
    defaults['key'+action]=codes[i];
    defaults['pad'+action]='BTN '+(i+1);
  }
  const state={...defaults};
  try {
    const saved=JSON.parse(localStorage.getItem(storage));
    if(saved){
      for(const row of Object.values(screens).flat()){
        if(row.values?.includes(saved[row.key]))state[row.key]=saved[row.key];
      }
      for(const k of Object.keys(defaults)){
        const valid=k.startsWith('key')?/^[A-Z0-9]{1,12}$/:/^BTN ([1-9]|1[0-2])$/;
        if(/^(key|pad)[A-Z]/.test(k)&&typeof saved[k]==='string'&&valid.test(saved[k]))state[k]=saved[k];
      }
    }
  }catch{}
  function save(){try{localStorage.setItem(storage,JSON.stringify(state));}catch{}}
  let tab=0, panel='', cursor=0, parentCursor=0, dialog='', accept=false, active=false;
  let backing,actions=[],capture=false;
  const current=()=>panel||sections[tab];
  const mapping=()=>panel==='KEYS'||panel==='GAMEPAD';
  const rows=()=>screens[current()]||[];
  const selected=()=>rows()[cursor];
  const mapKey=i=>(panel==='KEYS'?'key':'pad')+bindings[i];
  const clamp=(v,n)=>Math.max(0,Math.min(n-1,v));
  const wrap=(v,n)=>(v+n)%n;
  function hit(name,x,y,w,h,run,shape,pressed){
    const b=document.createElement('button');
    b.type='button';b.setAttribute('aria-label',name);
    if(pressed!==undefined)b.setAttribute('aria-pressed',pressed);
    Object.assign(b.style,{left:x/12.8+'%',top:y/7.2+'%',width:w/12.8+'%',height:h/7.2+'%'});
    if(shape)b.style.clipPath='polygon('+shape.map(([a,z])=>((a-x)*100/w)+'% '+((z-y)*100/h)+'%').join(',')+')';
    b.addEventListener('click',e=>{run(e);render();});
    actions.push(b);
  }
  function section(i){
    tab=wrap(i,sections.length);cursor=0;panel='';capture=false;
  }
  function back(){
    if(dialog){dialog='';return;}
    if(capture){capture=false;return;}
    if(panel){panel='';cursor=parentCursor;return;}
    location.href='index.html?mode=options';
  }
  function adjust(i,d){
    cursor=i;
    const row=selected();
    if(!row?.values)return;
    const values=row.values;
    state[row.key]=values[clamp(values.indexOf(state[row.key])+d,values.length)];
    save();
  }
  function enter(i){
    cursor=i;
    if(mapping()){
      if(panel==='KEYS')capture=!capture;
      else setBinding('BTN '+(Number(state[mapKey(i)].split(' ')[1])%12+1));
      return;
    }
    const row=selected();
    if(!row){back();return;}
    if(row.page){
      panel=row.page;parentCursor=i;cursor=0;
    }else adjust(i,state[row.key]===row.values.at(-1)?1-row.values.length:1);
  }
  function setBinding(code){
    const key=mapKey(cursor);
    const conflict=bindings.findIndex((_,j)=>state[mapKey(j)]===code);
    if(conflict>=0)state[mapKey(conflict)]=state[key];
    state[key]=code;capture=false;save();
  }
  function restore(ok){
    if(ok){Object.assign(state,defaults);save();}
    dialog='';accept=false;
  }
  function arrow(x,y,dir,col=gold,k=1){
    const pts=[[-10,-15],[11,0],[-10,15],[-5,0]].map(([u,v])=>[x+u*dir*k,y+v*k]);
    poly(pts,col,ink,5);poly(pts,col);
  }
  // Os três cortes de cada lado apontam para o espelho central.
  const cuts=[
    [[0,43],[65,13],[279,0],[319,83],[289,144],[59,164],[14,124]],
    [[14,18],[273,0],[316,50],[292,141],[74,164],[0,107]],
    [[0,35],[46,12],[263,0],[320,99],[236,158],[74,148],[23,121]]
  ];
  function category(i){
    const n=i%3,right=i>2,chosen=tab===i;
    const left=[56,23,53][n],x=right?960-left:left,y=[90,268,448][n];
    const pts=cuts[n].map(([u,v])=>[x+(right?320-u:u),y+v]);
    glass(pts,[x,y,320,164],()=>{
      ctx.save();ctx.translate(x,y);optionArt[i]();ctx.restore();
      ctx.fillStyle=gradient(0,y+85,0,y+156,'#07122b00','#050c26dd');
      ctx.fillRect(x,y+85,320,80);
    },{color:chosen?gold:null,depth:6,glint:chosen?1:0});
    const cx=x+160+(right?-12:12),cy=y+142;
    const caption=sections[i];
    const half=caption.length*11+36;
    ctx.save();ctx.translate(cx,cy);ctx.rotate(right?.054:-.054);
    poly([[-half-18,16],[-half+9,-13],[half+18,-18],[half-6,16],[0,21]],ink,ink,4);
    poly([[-half-9,12],[-half+5,-5],[half,-15],[half-6,9],[5,17]],chosen?'#9c351e':'#204978');
    poly([[-half-13,16],[half-5,12],[4,21]],chosen?gold:blue);
    type(caption,0,-3,32,chosen?gold:'silver',185);
    ctx.restore();
    hit(caption,x,y,320,166,()=>section(i),pts,chosen);
  }
  function heading(showCategory = true, categoryArrows = true){
    for(const d of [-1,1]){
      ctx.save();ctx.translate(640,48);ctx.scale(d,1);
      poly([[105,-15],[248,-22],[183,5],[134,9]],ink);
      poly([[119,-9],[223,-16],[171,-3],[124,1]],gold);
      poly([[112,9],[191,3],[151,16],[104,18]],'#c94735',ink,3);
      ctx.restore();
    }
    type('OPTIONS',640,44,58,gold,342,-.04);
    star(ctx,798,14,9);
    if (!showCategory) return;
    const label=current();
    poly([[487,115],[777,102],[753,154],[515,150]],ink,ink,4);
    poly([[492,113],[759,105],[703,111],[516,118]],blue);
    type(label,640,130,32,'silver',226,-.025);
    if(categoryArrows && !panel){
      for(const d of [-1,1]){
        const x=640+151*d;
        arrow(x,131,d,gold,.91);
        hit(d<0?'Categoria anterior':'Próxima categoria',x-32,98,64,64,()=>section(tab+d));
      }
    }
  }
  const VISIBLE=5;
  const windowStart=()=>Math.max(0,Math.min(cursor-2,rows().length-VISIBLE));
  function settingRow(row,i){
    const total=rows().length,shown=Math.min(total,VISIBLE),first=total>shown?windowStart():0;
    if(i<first||i>=first+shown)return;
    drawSettingRow(row,i,337+(i-first-(shown-1)/2)*87);
  }
  // The SFF exporter draws a single row without the preview's scrolling window.
  function drawSettingRow(row,i,y,showArrow=true){
    const selected=i===cursor;
    const tilt=i%2===0?1:-1;
    const w=selected?516:484,x=640-w/2;
    const pts=[[x,y-6],[x+27,y-32-tilt*2],[x+w-45,y-33+tilt*3],[x+w,y-16],
      [x+w-11,y+22],[x+w-68,y+35],[x+35,y+32],[x+9,y+21]];
    const tone=selected?gold:blue;
    glass(pts,[x,y-36,w,72],()=>{
      ctx.fillStyle=selected?gradient(0,y-34,0,y+34,'#ffeb89','#ffb12f','#be4c18'):
        gradient(0,y-34,0,y+34,'#37678e','#14345d','#0a1839');
      ctx.fillRect(x,y-36,w,72);
      dots(loop(pts),x,y-35,103,69,6,'#0a112e42');
      if(row.values)poly([[656,y-37],[x+w,y-37],[x+w,y+37],[629,y+37]],'#081834',ink,3);
    },{color:selected?gold:null,depth:4,glint:selected?1:null,grid:true});
    if(selected)arrow(x-9,y,1,gold,1.1);
    type(row.name,row.values?520:638,y-2,selected?27:25,'silver',row.values?204:365,-.014*tilt);
    if(row.values){
      const value=state[row.key],j=row.values.indexOf(value);
      type(row.format(value),750,y-1,selected?27:24,tone,136);
      for(const d of [-1,1]){
        const ax=750+d*88;
        arrow(ax,y,d,j+d<0||j+d>=row.values.length?'#506685':tone,.73);
        hit((d<0?'Diminuir ':'Aumentar ')+row.name,ax-32,y-35,64,70,()=>adjust(i,d));
      }
      hit(row.name+' · '+row.format(value),x,y-35,630-x,70,()=>{cursor=i;},null,selected);
      hit('Alternar '+row.name,696,y-34,108,68,()=>enter(i));
    }else{
      if(showArrow)arrow(x+w-47,y,1,tone,.9);
      hit(row.name,x,y-37,w,74,()=>enter(i),pts,selected);
    }
  }
  function meter(){
    const row=selected();
    if(!row?.values)return;
    const n=row.values.length,idx=row.values.indexOf(state[row.key]);
    const steps=Math.min(20,n),filled=n<=20?idx+1:Math.round((idx/(n-1))*steps);
    const w=290,step=w/steps,y=548;
    poly([[460,y+1],[478,y-21],[824,y-20],[802,y+20],[472,y+18]],ink,ink,4);
    for(let j=0;j<steps;j++){
      const x=494+j*step;
      poly([[x+7,y-12],[x+step+4,y-12],[x+step-3,y+12],[x,y+12]],
        j<filled?gradient(0,y-12,0,y+12,ice,gold,'#ef611e'):'#2c4665','#070f23',1.6);
    }
    for(const d of [-1,1])arrow(640+174*d,y,d,blue,.7);
    hit('Reduzir um passo',427,y-27,65,54,()=>adjust(cursor,-1));
    hit('Aumentar um passo',790,y-27,65,54,()=>adjust(cursor,1));
    hit('Ajustar escala de '+row.name,492,y-27,298,54,e=>{
      const b=e.currentTarget.getBoundingClientRect();
      const at=e.detail?clamp(Math.floor(n*(e.clientX-b.left)/b.width),n):Math.floor(n/2);
      state[row.key]=row.values[at];save();
    });
  }
  function bindingsPanel(){
    bindings.forEach((key,i)=>{
      const x=i<6?520:761,y=201+(i%6)*60;
      const col=i===cursor?gold:blue;
      const path=[[x-108,y-20],[x+113,y-24],[x+101,y+22],[x-116,y+20]];
      glass(path,[x-116,y-25,230,50],()=>{}, {color:i===cursor?col:null,depth:3,glint:null,grid:true});
      type(key,x-60,y,18,'silver',78);
      type(state[mapKey(i)],x+40,y,20,col,99);
      hit(key+' · '+state[mapKey(i)],x-116,y-26,230,52,()=>enter(i),path,i===cursor);
    });
    if(capture){
      poly([[383,304],[900,290],[882,402],[388,412]],ink,gold,5);
      type('PRESS A KEY',640,347,34,gold);
      hit('Cancelar tecla',380,290,525,122,()=>{capture=false;});
    }
  }
  function message(title,lines){
    const points=[[407,259],[478,209],[835,216],[873,285],[841,450],[767,478],[431,463]];
    glass(points,[406,208,469,274],()=>{},{color:blue});
    type(title,640,272,29,gold,362);
    ctx.save();ctx.fillStyle=ice;ctx.font='italic bold 21px sans-serif';ctx.textAlign='center';
    lines.forEach((s,i)=>ctx.fillText(s,640,326+i*31,375));
    ctx.restore();
    type('OK',640,432,22,gold);
    hit('Fechar',405,210,470,273,back);
  }
  function footer(){
    for(const t of [0,1]){
      ctx.save();if(t){ctx.translate(1280,0);ctx.scale(-1,1);}
      poly([[0,654],[214,666],[185,714],[0,720]],ink);
      poly([[0,660],[204,669],[181,708],[0,720]],t?'#9a4123':'#274065');
      poly([[0,661],[204,669],[0,665]],t?gold:ice);
      ctx.restore();
      arrow(t?1247:29,685,t?1:-1,t?ice:gold);
      type(t?'DEFAULTS':'BACK',t?1157:108,685,t?19:21,'silver',t?143:116,t?-.03:.03);
    }
    hit('Voltar',0,646,205,74,back);
    hit('Restaurar padrões',1070,646,210,74,()=>{capture=false;dialog='reset';accept=false;});
    if(dialog){
      ctx.fillStyle='#031026be';ctx.fillRect(0,0,1280,720);
      glass([[335,269],[894,242],[945,298],[914,449],[383,474],[323,404]],
        [322,241,626,234],()=>{},{color:gold});
      type('RESET ALL SETTINGS',640,315,32,'silver',473);
      actions=[];
      panes=[];sparkles=[];
      for(const [i,word] of ['NO','YES'].entries()){
        const x=520+i*240;
        if(i===+accept)poly([[x-88,373],[x+95,365],[x+81,420],[x-98,426]],ink,gold,3);
        type(word,x,394,28,i===+accept?gold:'silver');
        hit(i?'Confirmar restauração':'Cancelar restauração',x-99,362,197,68,()=>restore(!!i));
      }
    }
  }
  function render(){
    const focus=buttons.contains(document.activeElement)?document.activeElement.dataset.slot:null;
    actions=[];panes=[];sparkles=[];
    ctx.clearRect(0,0,1280,720);
    if(!backing){
      backdrop(art.mugena);
      backing=document.createElement('canvas');
      backing.width=ctx.canvas.width;backing.height=ctx.canvas.height;
      backing.getContext('2d').drawImage(ctx.canvas,0,0);
    }else ctx.drawImage(backing,0,0,1280,720);
    hit('Voltar ao menu',0,0,256,82,()=>location.href='index.html?mode=options');
    sections.forEach((_,i)=>category(i));
    heading();
    if(mapping())bindingsPanel();
    else if(panel==='ABOUT')message('MUGENA',['Prévia do screenpack de vidro','Ajustes salvos neste navegador.','O jogo instalado fica intacto.']);
    else if(panel==='FOLDER')message('GAME FOLDER',['No Android, esta opção abre','o seletor de pastas do sistema.','A prévia não acessa seus arquivos.']);
    else{rows().forEach(settingRow);meter();}
    footer();
    actions.forEach((b,i)=>{b.dataset.slot=i;});
    buttons.replaceChildren(...actions);
    if(focus!=null&&actions[focus])actions[focus].focus({preventScroll:true});
    const row=selected();
    output.textContent=dialog?'Restaurar todos os padrões?':capture?'Pressione uma tecla':
      [current(),mapping()?bindings[cursor]:row?.name,row?.values?row.format(state[row.key]):''].filter(Boolean).join(' · ');
  }
  function keydown(e){
    if(!active||e.altKey||e.ctrlKey||e.metaKey)return;
    const key=e.key,confirm=key==='Enter'||key===' ';
    if(e.repeat&&(confirm||key==='Escape'))return;
    if(capture){
      if(key==='Escape')capture=false;
      else{
        const code=(key===' '?'SPACE':key.toUpperCase().replace(/^ARROW/,''));
        if(!/^[A-Z0-9]{1,12}$/.test(code))return;
        setBinding(code);
      }
    }else if(confirm&&e.target.matches('button'))return;
    else if(key==='Escape'||key==='Backspace')back();
    else if(dialog){
      if(confirm)restore(accept);
      else if(key==='ArrowLeft'||key==='ArrowRight')accept=!accept;
      else return;
    }else if(key==='F1')section(3);
    else if(key==='F2')section(1);
    else if(key.toLowerCase()==='q'||key.toLowerCase()==='e')section(tab+(key.toLowerCase()==='e'?1:-1));
    else if(confirm)enter(cursor);
    else if(key.startsWith('Arrow')){
      const dx=+(key==='ArrowRight')-+(key==='ArrowLeft');
      const dy=+(key==='ArrowDown')-+(key==='ArrowUp');
      if(mapping()){
        if(dy)cursor=wrap(cursor+dy,bindings.length);
        else if(panel==='GAMEPAD'){
          const button=Number(state[mapKey(cursor)].split(' ')[1]);
          setBinding('BTN '+(wrap(button-1+dx,12)+1));
        }else cursor=clamp((cursor+6)%12,bindings.length);
      }
      else if(rows().length){
        if(dy)cursor=wrap(cursor+dy,rows().length);
        else adjust(cursor,dx);
      }
    }else return;
    document.activeElement.blur();
    e.preventDefault();render();
  }
  async function prepare(){
    const missing=['mugena','arenas','options-game','options-team-left','options-team-right'].filter(name=>!art[name]);
    if(missing.length)await loadArt(missing);
    render();
  }
  function reveal(){
    active=true;
    view.hidden=false;
    const main=document.querySelector('main');
    main.classList.add('selecting');main.setAttribute('aria-label','Options');
    document.title='MugenA • Options';
    document.querySelector('#help').textContent='Q e E mudam de categoria. Use cima e baixo para escolher, esquerda e direita para ajustar, Enter para abrir e Esc para voltar.';
    document.addEventListener('keydown',keydown);
    requestAnimationFrame(reflections);
  }
  if(!view.hidden)prepare().then(reveal).catch(error=>{
    output.className='';output.textContent=error.message;console.error(error);
  });
  return {prepare,reveal};
})();
