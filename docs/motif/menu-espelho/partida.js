// Ordem de seleção e arena via URL. A mesma composição acompanha a revanche.
const matchPreview = (() => {
  const query=new URLSearchParams(location.search);
  const size=(s,base=1)=>/^[1-4]$/.test(s)?Number(s):base;
  const ids=side=>(query.get('p'+(side+1))||'').split(',')
    .filter(s=>/^(?:[0-9]|1[0-5])$/.test(s)).slice(0,4).map(Number);
  function lineup(side){
    const list=ids(side);
    return list.concat(preset[side].filter(i=>!list.includes(i))).slice(0,4);
  }
  function teams(base){
    return [0,1].map(side=>lineup(side).slice(0,
      size(query.get('n'+(side+1)),size(query.get('times'),ids(side).length||base))));
  }
  const arena=(base=0)=>/^[0-3]$/.test(query.get('arena'))?Number(query.get('arena')):base;
  function route(file,teams,arena,extra={}){
    const [a,b]=teams;
    const sizes=a.length===b.length?{times:a.length}:{n1:a.length,n2:b.length};
    return file+'.html?'+new URLSearchParams({...sizes,p1:a.join(','),p2:b.join(','),arena,...extra});
  }
  function selection(teams,arena){
    return 'selecao.html?'+new URLSearchParams({p1:teams[0].length,p2:teams[1].length,
      team1:teams[0].join(','),team2:teams[1].join(','),arena});
  }
  return {teams,lineup,arena,route,selection};
})();
