(() => {
  // Altura da tira em unidades do desenho de 1280 × 720, seguida das artes.
  // As duas metades de cada sequência se alternam entre a lateral e o centro.
  const esquerda = [
    [410, 43], [265, 16], [306, 9, 15], [270, 42], [330, 38],
    [390, 36], [265, 7], [360, 27], [260, 11], [344, 32],
    [345, 21], [255, 5], [357, 20], [380, 12], [298, 6, 19],
    [200, 39], [350, 17], [310, 34], [360, 30], [345, 24]
  ];
  const direita = [
    [405, 4], [270, 25], [365, 33], [295, 14, 10], [230, 8],
    [338, 37], [350, 1], [290, 28], [327, 29], [330, 44],
    [354, 26], [232, 3], [355, 35], [340, 23], [305, 18, 13],
    [350, 2], [337, 22], [350, 41], [267, 31], [310, 40]
  ];
  const pagina = document.querySelector(".pagina");
  const largura = 360;
  const velocidade = 36;
  const carrossel = document.createElement("div");
  carrossel.className = "faixa";
  pagina.append(carrossel);
  const medida = unidades => (unidades / 12.8) + "cqw";
  const focoVertical = new Map([[1, 12], [4, 12], [6, 15], [9, 15], [10, 15], [13, 15],
    [15, 12], [17, 7], [19, 15], [21, 25], [23, 18], [24, 26], [26, 20],
    [27, 8], [29, 20], [30, 20], [32, 15], [33, 25], [43, 30], [44, 18]]);

  function criarTira([altura, ...artes], topo) {
    const tira = document.createElement("div");
    tira.className = "tira";
    tira.style.top = medida(topo);
    tira.style.height = medida(altura);
    for (const numero of artes) {
      const imagem = new Image();
      imagem.alt = "";
      imagem.src = "quadros/" + String(numero).padStart(2, "0") + ".webp";
      imagem.style.objectPosition = "50% " + (focoVertical.get(numero) ?? 50) + "%";
      tira.append(imagem);
    }
    return tira;
  }

  function coluna(faixas, lado, inicio) {
    const trilho = document.createElement("div");
    trilho.className = "coluna";
    trilho.style.left = medida(lado * largura);
    let ciclo = 0;
    for (const faixa of faixas) {
      trilho.append(criarTira(faixa, ciclo));
      ciclo += faixa[0];
    }
    trilho.style.height = medida(ciclo);

    // Cobre as duas metades da janela inclinada, inclusive durante a volta.
    let repetido = 0;
    for (const faixa of faixas) {
      if (repetido >= 1128) break;
      trilho.append(criarTira(faixa, ciclo + repetido));
      repetido += faixa[0];
    }
    carrossel.append(trilho);
    const animacao = trilho.animate(
      [{ transform: "translateY(-100%)" }, { transform: "translateY(0)" }],
      { duration: ciclo * 1000 / velocidade, iterations: Infinity, delay: -(ciclo - inicio) * 1000 / velocidade }
    );
    animacao.pause();
    return animacao;
  }

  // A segunda página entra pela direita enquanto a primeira sai pela esquerda.
  // Duas voltas horizontais por volta vertical fecham o ciclo na mesma imagem.
  const animacoes = [];
  for (const inicio of [0, 4]) {
    animacoes.push(
      coluna(esquerda, inicio, 5930), coluna(direita, inicio + 1, 3030),
      coluna(esquerda, inicio + 2, 2620), coluna(direita, inicio + 3, 6110)
    );
  }
  const duracao = animacoes[0].effect.getTiming().duration;
  const lateral = carrossel.animate(
    [{ transform: "translateX(0)" }, { transform: "translateX(-100%)" }],
    { duration: duracao / 2, iterations: Infinity }
  );
  lateral.pause();
  animacoes.push(lateral);
  const imagens = Array.from(pagina.querySelectorAll("img"));
  Promise.allSettled(imagens.map(imagem => imagem.decode())).then(() => {
    for (const animacao of animacoes) animacao.play();
  });
})();
