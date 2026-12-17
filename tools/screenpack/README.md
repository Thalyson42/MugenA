# Screenpack Espelho

Os recursos prontos ficam em `data/MugenA`. Consulte o LEIA-ME.txt dessa pasta
para instalar o pacote ou escolher outra grade.

Para gerar o ZIP na raiz do repositório, execute
`python3 tools/screenpack/archive.py MugenA-Screenpack.zip`.
O comando exige somente a biblioteca padrão do Python.

Para refazer a arte, use `python3 tools/screenpack/pack.py` com Chromium,
Playwright, NumPy e Pillow disponíveis. Ele usa o material de
`docs/motif/menu-espelho` para gerar os arquivos SFF e system.snd.
Os arquivos hud-v2 são gerados separadamente por `tools/glass-hud/pack.py`.

Os DEF de cada grade compartilham os mesmos SFF. Em Title Info,
`menu.preview.priority = 1` dá preferência aos sprites em relação à
mídia externa. `menu.roll.spr` aponta para o primeiro quadro intermediário
da roleta no SFF. Cada opção usa sete quadros entre a sua posição central
e a próxima, e a engine usa a sequência inversa ao subir no menu.
`menu.transition.spin` controla o giro inicial em ticks e
`menu.transition.time` controla a duração da animação de saída após o giro.

No Android, `menu.itemname.online = "Online"` em `[Title Info]` habilita a
entrada LAN entre Watch e Options. Sem essa chave, os motifs antigos
mantêm a ordem anterior. Os quadros da roleta correspondem às entradas
visíveis. Ao alterar a lista, atualize também `menu.js`, as referências
`menu.preview.*` e o `system.sff` gerado.

A opção `mugena.glasshud = 1` em Files do fight.def usa o próprio SFF
de luta e o layout hud-v2.def da mesma pasta. A referência de tamanho
dos retratos em Info é expressa em unidades de personagem com largura 320.

## Interface opcional do motif

A seção `[MugenA Extensions]` com `version = 1` habilita a leitura das
opções extras. As chaves `select.advanced` e `options.advanced` habilitam
cada tela separadamente. Options em categorias é específico do Android.
Ausência da seção, versão desconhecida ou falta do SFF preservam as telas
padrão. Uma máscara inválida afeta somente a seleção. A chave
`transition.enabled = 0` desliga a transição de saída do menu.

O exportador usa `interface.js` para gerar `interface.sff` e `panes.def`.
Os painéis 0–9 e 10–19 representam as formações de um a quatro jogadores
de cada lado. A grade inicia em `grid.start` (20 ou 36) e ocupa até 64
painéis em ordem de leitura. O painel 100 pertence ao cenário.

Com `select.pages = 1`, a grade de 16 posições pode crescer para 64.
Acima de 64 personagens, cada página individual usa os painéis 36–99
(8 × 8). No multiplayer, o P1 usa os painéis 101–124 e o P2 usa 125–148
em duas grades independentes de 8 × 3. Os sprites 16,0 e 16,1 de
`interface.sff` indicam C e Z acima do P1 e abaixo do P2, respectivamente.
C e Z mudam de página, assim como o direcional nas bordas horizontais.

- `box` define x, y, largura e altura nas coordenadas do motif. `mask`
  recebe de 3 a 16 pares x,y relativos à caixa quando `portrait.mask = 1`.
- `transform` aceita zoom, ângulo e cisalhamento horizontal. O padrão é 1,0,0.
- `name` define centro x, referência y, largura e altura do texto.
  `character` define eixo x, base y e tamanho máximo do sprite animado.
- `character.preview` lê até 16 quadros da ação AIR em `character.action`.
  Use 0 em `character.preview` para economizar memória em elencos grandes.
- `character.palette = 1` habilita o seletor com `character.preview = 1`
  e os sprites 14,0 e 14,1 de `interface.sff`. A seleção lê o grupo 1
  do SFF e completa as posições ausentes com `pal1` a `pal12` do DEF.
  O número na tela é a posição na lista de cores disponíveis. A luta
  recebe o índice original da paleta. Sem essa extensão, a confirmação
  continua usando o mapeamento de botões do personagem.
- `stage.preview` usa um sprite do SFF do cenário. Para escolher a imagem,
  defina `preview.spr = grupo,número` em `[BGdef]`. A engine usa o primeiro
  `spriteno` de uma camada BG quando essa chave está ausente.
- `reflection.period` é a duração do reflexo em ticks. Zero desliga o movimento.
- `comic.bg = 1` usa o fundo configurado nos grupos `[ComicBG...]`
  nas telas avançadas e mantém a fase da rolagem ao alternar com o título.
- `options.rows` define centro x, centro y, espaçamento e largura das linhas.
  `options.card.1` até `options.card.6` definem as posições x,y das categorias.
- `online.font` seleciona a fonte do menu Online. O Espelho usa três vezes
  a resolução de `ui.font` nos glifos, mantendo as mesmas proporções.

O grupo 1 contém o fundo e o cabeçalho da seleção. Os grupos 10 a 13
guardam base, reflexo e contornos dos dois lados. Os grupos 30 a 35
guardam os elementos de Options. Os valores e comandos vêm da engine.

O grupo 36 é opcional e habilita Joystick Config dentro de Options no
Android. Os sprites 0, 1 e 2 são o controle, o anel de foco e a faixa
selecionada. As posições em `controller.js` correspondem a `Options_DrawPad`.
O Android fornece as atribuições e os nomes dos comandos ao abrir a tela e
depois de editar um botão. Sem esses sprites, o menu usa a tela simples do
aplicativo. O editor touch compartilha o layout e as áreas de toque da luta.
