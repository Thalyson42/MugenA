# Modo Beat 'em Up: plano de implementação

Branch: `beat-em-up`, criada a partir de `feature/smart-fit` (c845d32).
Estado: etapas 0, 1, 2, 3, 4, 5, 6, 7 e 8 implementadas (ver [FORMAT.md](FORMAT.md)); o resto é plano. Tudo abaixo vem da leitura do código atual e deve ser
validado quando cada etapa for implementada. Referências a arquivos e funções são do repositório hoje.

## 1. Objetivo e princípios

Um modo de jogo em que 1 a 4 jogadores avançam por fases de rolagem lateral, enfrentam ondas de inimigos, pegam itens e armas,
assistem a cinemáticas e enfrentam chefes. Tudo isso a partir de arquivos que a comunidade edita e coloca em pastas, como no MUGEN.
Não haverá editor agora.

Princípios:

1. **Tudo é dado, nada é fixo no código.** Fases, ondas, inimigos, itens, armas, HUD, músicas e cinemáticas vêm de arquivos de texto
   (`.def`, `.cns`, `.air`) e de `.sff` / `.snd`, nos formatos que os autores de MUGEN já conhecem.
2. **Reaproveitar o que o motor já faz bem.** Personagens, estados, comandos, animações, colisão, helpers, projéteis, Explod,
   storyboards, câmera, cenários 2D e 3D, tela de seleção, continue, resultados, rollback e verificação de conteúdo online.
3. **Um inimigo é um personagem.** Quem sabe fazer um personagem MUGEN sabe fazer um inimigo. O que o modo acrescenta são
   triggers, controladores e seções de arquivo novas, sempre opcionais.
4. **Determinismo desde o início.** Todo estado do modo cabe em estruturas simples copiáveis, para o rollback online funcionar sem
   retrabalho (etapa 8).
5. **Falhar com mensagem útil.** Sem editor, o autor depende do log. Todo erro de conteúdo diz arquivo, linha e o que se esperava.
   Haverá um validador de pacote por linha de comando.
6. **HUD é placeholder.** Reutiliza as barras de vida do `fight.def` e do `[Simul Lifebar]`, mais um arquivo de HUD próprio, opcional.

## 2. O que o motor já oferece (e o que falta)

### 2.1 Aproveitável quase como está

| Peça | Onde | Uso no modo |
| --- | --- | --- |
| Personagem completo: `.def`, `.cmd`, `.cns`, `.air`, `.sff`, `.snd`, paletas | `char.c`, `statedef.c`, `cnsparse.c`, `cmdinput.c`, `anim.c`, `sff.c` | Jogáveis, inimigos, chefes, props, itens e armas. |
| Triggers e controladores, com expressões compiladas | `expr.c`, `trigger.c`, `sctrl.c` | Lógica de inimigos e condições de onda (mesma sintaxe de `triggerall`). |
| Helpers, projéteis, Explod, Target*, Bind, HitDef, throws | `helper.c`, `explod.c`, `playerstate.c` | Ataques, agarrões, efeitos, armas arremessáveis. |
| IA que injeta teclas virtuais no buffer de entrada | `ai.c` (`Ai_UpdatePlayer`) | O cérebro do inimigo pode usar o mesmo caminho: gera teclas e o `.cmd` do inimigo as interpreta. |
| Storyboards | `storyboard.c` (`Storyboard_PlayFile`) | Cinemáticas e telas de texto, sem trabalho novo. |
| Cenários 2D e 3D, parallax, BGCtrl | `bg.c`, `bg3d.c`, `stage3d.c`, `camera.c` | Fundos das fases. O `docs/3D-STAGES.md` continua valendo. |
| Seleção de personagens, continue, resultados, pausa | `select.c`, `continue.c`, `result.c`, `pausemenu.c` | Escolha do herói, "continue?", fim de fase. |
| Barras de vida, retratos, nomes até P8 | `match.c` (`Fight_DrawHud`), `fight.h` | HUD placeholder dos jogadores. |
| Equipe de até 4 por lado, P1..P8 | `simul_layout.h`, `select.c` | Até 4 heróis no lado 1. |
| Mapa de ações do jogador com teclas virtuais e touch | `playerinput.c`, `keyboard.c`, `pads.c` | Controles dos heróis, sem trabalho novo. |
| Rollback, snapshots delta, resync, manifestos de conteúdo | `rollback.c`, `online_state.c`, `content_diag.c` | Co-op online; verificação de arquivos do pacote. |
| `Coord` já tem `z`, e a física já soma `vel.z` em `pos.z`; o personagem já lê `attack.z.width` e `walk.up/down`, `run.up/down` | `video.h`, `playerstate.c`, `char.c` | Base do eixo de profundidade (nomes nativos reaproveitados, ver FORMAT.md). |
| `ScreenLoop` com callbacks (init, update, tick, draw) | `gameloop.c` | O modo entra como mais um loop de luta. |
| Opções de cenário `[PlayerInfo]` p1startz..p4startz, `zoffset` | `stage.h`, `matchload.c` | Pontos de partida em profundidade. |

### 2.2 O que o motor assume e o modo precisa mudar

| Suposição atual | Onde | O que o modo precisa |
| --- | --- | --- |
| Duas equipes. Vitória e derrota saem de `match_members[2]` | `round.c` (`Round_RunState`), `matchload.c` (`Match_CheckOver`) | Um diretor de fase decide fim de luta. A máquina de rounds fica em estado "luta" contínuo, sem timer. |
| Rounds, intro "Round 1 / Fight", KO e vitória | `round.c`, `Round_AddAnnouncements` | Desligar por flag do modo. Anúncios próprios ("GO!", "Stage Clear") por `fightfx`/HUD. |
| No máximo 8 jogadores principais e 56 helpers (`players[65]`) | `simul_layout.h` | Orçamento de "atores": inimigos como `Player` completo em índices acima de 8, dividindo a reserva dos helpers. Auditar suposições de índice, como foi feito no P16 (`07-simul-expandido.md`). |
| Cada lutador pertence a um membro de equipe (`TeamSel`) | `select.c`, `matchload.c` | Inimigos não entram em `TeamSel`. São criados pelo diretor com `Player_Create(CharData*)` e `team_side = 2`. |
| Colisão e empurrão em 2D | `Players_CheckHits`, `Players_Push`, `Player_CanHit`, `Projectiles_*` | Teste de profundidade em todos eles (seção 4.1). |
| Câmera segue só em x e y de jogo | `camera.c` | Trava de seção, limites móveis, segue o grupo em x, e a faixa de profundidade vira altura de tela. |
| Desenho ordena por `sprpriority` | `gameloop.c:487-514` | Ordenar por profundidade dentro da mesma prioridade, e sombra no chão da profundidade do ator. |
| O hit loop é O(n²) por pares | `playerstate.c:922` | Com 20 a 40 atores precisa de filtro por equipe e por proximidade antes dos pares. |
| IA de luta aprende movimentos (`.aib`) | `ai.c` | Inimigos precisam de cérebro simples, determinístico e configurável. |
| Menu principal sem entrada para o modo | `title.c`, `gameflow.c` (estados 0 a 19) | Novo item de menu e novos estados de fluxo. |
| Lua só para console e `init.lua` | `luaapi.c` | Não usar Lua em jogo nesta fase (rollback exigiria adaptador de estado, ver `STATE_AUDIT.md`). |

## 3. Estrutura de conteúdo (o que o autor vê)

Uma pasta `beatemup/` ao lado de `chars/` e `stages/`, dentro da pasta de jogo escolhida. Cada subpasta é um **pacote** (campanha)
independente. O motor lista os pacotes encontrados e o jogador escolhe um.

```
beatemup/
  meu_pacote/
    pack.def                 manifesto do pacote (ordem das fases, heróis, HUD, regras, textos)
    players/<nome>/<nome>.def     heróis jogáveis (formato de personagem; seção [BeatEmUp] opcional)
    enemies/<nome>/<nome>.def     inimigos e chefes (formato de personagem; [BeatEmUp] com IA, pontos, drops)
    props/<nome>/<nome>.def       objetos: barris, caixas, portas, armadilhas (formato de personagem)
    items/<nome>.item             itens e armas no chão (ini; aponta para um prop e define efeitos)
    levels/<n>/level.def          fase: cenário, seções, ondas, eventos, música
    stages/                       cenários (formato de stage.def, mais [BeatEmUp])
    cinematics/                   storyboards (.def) usados como cinemáticas
    hud/hud.def (+ .sff)          HUD opcional; se faltar, usa o fight.def atual
    sound/, music/                BGMs e efeitos próprios do pacote
    common/beu_common.cns         estados comuns do modo (caminhar em Z, correr, agarrar...); sobrescrevível
```

Regras de resolução de caminhos: relativos à pasta do arquivo que os cita, depois à raiz do pacote, depois à pasta global
(`chars/`, `stages/`, `sound/`), como o MUGEN já procura. Assim um pacote pode reutilizar personagens e cenários normais do
MUGEN sem copiá-los.

### 3.1 `pack.def` (manifesto)

```ini
[Info]
name = "Meu Pacote"
author = "Fulano"
version = 1.0
mugenversion = 1.1
beuversion = 1                  ; versão do formato do modo

[Players]                       ; heróis selecionáveis (como select.def)
hero1, stage=default
hero2
chars/kfm/kfm.def               ; personagem comum do MUGEN também vale

[Levels]                        ; ordem da campanha
1 = levels/1/level.def
2 = levels/2/level.def
cinematic.intro = cinematics/intro.def
cinematic.ending = cinematics/ending.def

[Rules]
lives = 3
continues = 3
friendlyfire = 0                ; heróis se acertam?
dropin = 1                      ; segundo jogador entra no meio da fase
maxenemies = 8                  ; vivos ao mesmo tempo (limite do pacote, abaixo do limite do motor)
life.mul = 100                  ; escala de vida dos inimigos por dificuldade

[Hud]
def = hud/hud.def               ; opcional
```

### 3.2 `level.def` (a fase)

A fase é uma sequência de **seções**. Em cada seção a câmera trava, ondas nascem, e a seção termina quando uma condição é
verdadeira. As condições e as quantidades usam a sintaxe de expressão do motor.

```ini
[Level]
name = "Rua"
stage = stages/rua.def          ; cenário normal com [BeatEmUp]
bgm = music/rua.ogg
bgmvolume = 100
intro = cinematics/rua_intro.def   ; opcional, antes da fase
outro = cinematics/rua_fim.def     ; opcional, depois
start.pos = 40, 0, 120             ; x, y, z do primeiro herói; os outros ficam ao lado

[Section 1]
lock = 0                        ; 1 trava a câmera até a seção terminar
bound = 0, 640                  ; limites x da câmera nesta seção
clear = NumEnemy = 0 && SectionTime > 60   ; trigger de término (expressão)
next = 2

[Wave 1.1]
section = 1
when = SectionTime = 0          ; quando começa (expressão, avaliada por quadro)
spawn = thug, 2, 0              ; inimigo, quantidade, ponto de nascimento
spawn = thug_knife, 1, 1
delay = 30                      ; quadros entre aparições
from = right                    ; right, left, top, door:<id>, pos:x,y,z
drop = apple, 25                ; item e chance (%) ao morrer, por onda ou por inimigo
event = cutscene, cinematics/boss_warning.def

[Prop 1]
def = barrel
pos = 300, 0, 90
drop = apple, 50

[Item 1]
item = turkey
pos = 500, 0, 140

[Event boss_die]                ; evento disparado por nome, de uma onda ou de um estado
when = NumEnemy(boss) = 0
do = cinematic, cinematics/boss_end.def
do = lock, 0
do = endlevel
```

A lista de ações de evento (`do =`) é fechada e pequena: `cinematic`, `lock`, `bound`, `spawn`, `setvar`, `bgm`, `message`,
`endlevel`, `gameover`, `giveitem`, `shake`, `palfx`. Não há linguagem de script nova.

### 3.3 Inimigos, chefes, props

Um inimigo é um personagem MUGEN com uma seção opcional no `.def`:

```ini
[BeatEmUp]
type = enemy                    ; player, enemy, boss, prop
name = "Thug"
score = 100
ai = brain/basic.ai             ; perfil de IA (ver 4.3); padrão embutido se faltar
aggression = 60                 ; 0 a 100
attack.range = 30, 12           ; alcance x e z antes de atacar
token = 1                       ; usa ficha de ataque (só N inimigos atacam juntos)
drop = apple, 20
lifebar = small                 ; small, boss, none
spawn.anim = 5000               ; anim opcional de entrada
```

Chefes usam `type = boss`, fases de vida pelo próprio `.cns` (`Life < X`), e `lifebar = boss`.

Props (barris, caixas) são personagens com `type = prop`, sem comandos. Quebram por HitDef, tocam um estado de morte e soltam
itens com `[Drop]`. Armadilhas e portas também são props.

### 3.4 Itens e armas

`items/<nome>.item` (ini simples, uma peça por arquivo):

```ini
[Item]
name = "Maçã"
prop = props/apple/apple.def    ; aparência e física: é um prop comum
pickup = walk                   ; walk (encostar), button, auto
sound = 3, 0
[Effect]
life = +30
score = 50
power = 0
[Weapon]                        ; presente só em armas
type = melee                    ; melee, throwable, ranged
statebase = 6000                ; estados do herói usados enquanto empunha (ver abaixo)
anim.prefix = 600               ; anims do herói somadas ao empunhar
durability = 12                 ; usos ou golpes; 0 = infinita
throw.vel = 6, -3, 0
```

Arma = o herói troca de conjunto de estados enquanto empunha (`statebase`), e o `.cns` do herói traz esses estados. Isso é o jeito
que a comunidade MUGEN já usa para formas e poses. O motor oferece os triggers `WeaponID`, `WeaponType`, `WeaponDurability`
e os controladores `WeaponDrop`, `WeaponThrow`, `WeaponBreak`. A caixa de ataque da arma vem do `.air` do herói. Para armas com
visual próprio, o prop da arma é ligado por `Bind`.

### 3.5 Heróis

Um herói é um personagem com `type = player` na seção `[BeatEmUp]`: ataque especial que gasta vida ou barra, estados comuns de
caminhar em Z, correr, pular, agarrar, arremessar e levantar. Quem não quiser fazer tudo usa os **estados comuns do modo**
(`common/beu_common.cns`, carregado como o `stcommon` de hoje). O herói só define o que difere. Isso permite que um personagem
MUGEN comum já funcione de forma mínima (anda em Z, usa seus golpes, pula) e melhore aos poucos.

## 4. Mudanças e módulos de código

Novo diretório `src/beu/` (todo o código do modo), mais ganchos pequenos no motor, cada um atrás de `g_game->beu_active`
para não alterar o comportamento dos modos atuais.

### 4.1 Eixo de profundidade ("belt") — `beu_depth`

Base: `Player.pos.z` e `vel.z` já existem e a física já os integra. O que falta:

- **Convenção:** `pos.z` cresce em direção à câmera, em unidades do cenário. O desenho soma `z * zscale` ao y de tela (faixa de
  chão vertical) e escolhe a escala opcional por perspectiva.
- **Limites:** `[BeatEmUp]` do cenário define `ztop`, `zbottom`, `zscale` e perspectiva opcional. O mesmo vale por seção.
  Estes nomes seguem, na medida do possível, os usados pelo Ikemen GO para profundidade (`topbound`/`botbound`, `depth`,
  `attack.depth`), para facilitar a vida de quem já conhece. **Verificar nomes exatos antes de fixar o formato.**
- **Colisão:** um golpe acerta só se `|a.z - b.z| <= zwidth`, onde `zwidth` vem de `[Size] z.width` do alvo mais o `attack.depth`
  do HitDef (padrão pequeno, ajustável). Vale em `Player_CanHit`, `Player_Reverse`, `Players_Push`, projéteis e
  `TargetBind`. Para personagens comuns sem Z, `zwidth` grande desliga o teste e o motor se comporta como hoje.
- **Desenho:** ordenar por `sprpriority` e depois por `z`; sombra ancorada no chão da profundidade do ator; Clsn debug com a
  mesma regra. Exige mexer em `Player_Draw`, `Player_DrawShadow`, Explod e projéteis (herdam o `z` de quem os criou).
- **Controladores e triggers:** `PosSet z`, `PosAdd z`, `VelSet z`, `VelAdd z`, `VelMul z`, trigger `Pos Z`, `Vel Z`, `ZBound`.
  Hoje `Pos Z` lê `startz`; para o modo vira a profundidade real (flag por pacote, para não quebrar personagens antigos).
- **Estados comuns** de andar em Z (cima e baixo no chão) saem em `beu_common.cns`.

### 4.2 Diretor de fase — `beu_level` e `beu_director`

- `beu_level`: lê `level.def` para uma estrutura em memória (seções, ondas, props, itens, eventos). Compila as condições com um
  avaliador próprio (`beu_expr`, inteiro, sem `Random`): `Expr_Compile` precisa de um personagem para resolver nomes e uma fase não tem. Valida tudo no carregamento (referências existentes, nomes duplicados, ondas inalcançáveis) e escreve
  mensagens com arquivo e linha.
- `beu_director`: máquina de estados por quadro. Seção atual, relógio da seção, fila de nascimentos pendentes, flags de trava,
  filas de eventos. **Todo o estado é POD** (inteiros e arrays de tamanho fixo), copiável no snapshot do rollback.
- **Integração com o fluxo da luta:** uma flag `beu_active` faz `Round_Tick` pular timer, KO por equipe e anúncios de round,
  chamar `Beu_Tick()` a cada quadro e deixar o diretor decidir `round_state` (luta, fim, derrota). A derrota é: todos os heróis
  sem vidas. *Na etapa 2 o diretor já roda (`Beu_Run_Tick` antes do estado do round) e expõe fim de fase e game over; a troca do
  ciclo de rounds por este fluxo ficou para a etapa 5, junto com os menus.*
- **Câmera:** `camera.c` ganha limites dinâmicos por seção (`bound_left`, `bound_right`), trava, modo "segue o grupo" (média
  dos heróis vivos, com suavização) e aviso "GO" quando a seção libera.
- **Fronteiras do herói:** impedir que o herói saia da tela à esquerda e do limite de seção à direita (reaproveita
  `Player_ClampToStage` e `ScreenBound`).

### 4.3 Atores, spawn e IA — `beu_actor`, `beu_ai`

- **Atores:** inimigos, props e itens são `Player` criados com `Player_Create(CharData*)`, `team_side = 2` (inimigos) ou um valor
  neutro para props quebráveis, e `active` ao nascer. `PlayerCache` já compartilha dados do mesmo personagem entre vários
  atores. Quando um ator morre e some, o slot volta ao pool.
- **Orçamento:** os índices 9 a 64 são divididos entre atores e helpers por configuração do modo (por exemplo, 28 atores e 28
  helpers). `maxenemies` do pacote limita os inimigos vivos. Fora da tela e longe, o ator fica em "dormente" (não roda IA nem
  hit loop). Necessário porque `Players_CheckHits` é O(n²).
- **Auditoria de índices** (primeira tarefa da etapa 3): procurar suposições como "índice ≤ 8 é jogador principal", `team_slot`
  e `TeamSel` em `trigger.c`, `playerrel.c`, `statedef.c`, `match.c`, `continue.c` e `result.c`. O P16 já fez isso para 8
  jogadores e serve de roteiro.
- **IA de inimigo (`beu_ai`):**
  - Um cérebro simples e determinístico por perfil: aproximar, rodear, esperar, atacar, recuar, desviar, pegar arma.
  - Escreve teclas virtuais no mesmo buffer de entrada que `Ai_UpdatePlayer` usa. O `.cmd` do inimigo interpreta como qualquer
    personagem, então o autor controla os golpes pelo `.cmd` e pelos estados.
  - **Fichas de ataque** (`token`): só N inimigos atacam ao mesmo tempo, os outros rodeiam.
  - Triggers novos para lógica própria no `.cns`: `NearestHeroDist x/z`, `HeroCount`, `HasToken`, `SectionTime`, `EnemyAlive(id)`.
  - O sorteio usa o gerador determinístico do motor. Nada de `rand()`.
- **Spawn:** o diretor cria o ator no quadro certo, com animação de entrada opcional, e registra em `drop` e `score`.
- **Como ficou na etapa 3** (difere do texto acima onde indicado, ver FORMAT.md): os atores moram em slots reservados no topo da
  faixa de helpers (um gancho em `Helper_Create` os protege), são criados uma vez por tipo e reutilizados (não há `Player_Create`
  durante a luta); o cérebro não tem perfis nem triggers novos ainda; o estado "dormente" não foi feito (com poucos inimigos
  vivos o custo do hit loop é pequeno e a medição fica para a etapa 7). A auditoria de índices foi feita em torno do que o
  modo toca (slots, câmera, pontuação de time no `Players_Free`, `movecamera`, teclas de cima e baixo); não foi uma varredura
  de todos os arquivos listados acima.
- **Drops e pontos:** ao morrer, o ator avisa o diretor (hook no estado de KO), que sorteia o drop e soma a pontuação.

### 4.4 Itens, armas e props — `beu_item`

- Todo item e prop é um **ator** (personagem). Física, animação, sombra, rollback e colisão vêm sem código novo.
- `beu_item` acrescenta: leitura de `.item`, regra de pegar (`walk`, `button`, `auto`, com teste de `z`), aplicação de
  efeitos (vida, pontos, vidas, poder, arma) e o vínculo da arma com o herói (`statebase`, durabilidade).
- Props quebráveis usam HitDef normal, estado de morte do próprio `.cns` e o `[Drop]`.
- **Como ficou na etapa 4** (ver FORMAT.md): itens e props são personagens em slots reservados logo abaixo dos inimigos; itens são
  do time 0 (nada os atinge) e props do time 2. A arma ligou-se ao herói por 3 triggers (`WeaponID`, `WeaponType`,
  `WeaponDurability`) e 3 controladores (`WeaponDrop`, `WeaponThrow`, `WeaponBreak`) novos; o desgaste é automático a cada golpe
  que acerta. O arremesso usa o `HitDef` do próprio item no estado `throw.state`. `anim.prefix` não foi feito. A soma de pontos
  entre inimigos e objetos fica para o HUD (etapa 5). Nada foi testado em jogo real.

### 4.5 Fluxo, menus e HUD

- **Modo:** `GAME_MODE_BEATEMUP = 9` em `select.h`. Novo item de menu na tela de título (`system.def`: `menu.itemname.beatemup`,
  com padrão no Espelho e fallback de texto).
- **Estados de fluxo novos** em `gameflow.c`: 21 escolher pacote, 22 seleção de herói(s) (reuso de `Charsel_Run` com lista do
  pacote), 23 carregar fase, 24 jogar fase (`Match_Run` em modo BEU), 25 resultado da fase, 26 fim de campanha. Cinemáticas
  usam `Storyboard_PlayFile`.
  *Como ficou (etapa 5):* o 21 já era o online, então são só dois estados: 22 (pacote e herói, telas próprias) e 23 (prepara a
  fase e vai ao 11); resultados e continue são telas do próprio modo (`beu_menu.c`), decididas por `beu_flow.c`. Ver FORMAT.md.
- **Continue e game over:** `continue.c` e `result.c` com textos do modo; vidas e continues vêm de `[Rules]`.
- **HUD placeholder:** barras de vida dos heróis pelo `[Simul Lifebar]`; barra do inimigo mais recente acertado e barra de chefe
  desenhadas com o mesmo `FightBar` (parâmetros no `hud.def`, padrão no `fight.def`); contador de vidas e pontuação em
  fonte do sistema; seta "GO" usando animação do `fightfx`. Tudo substituível por `hud/hud.def` do pacote.
- **Controles:** reaproveita o mapa de P1..P4. Botões de touch ganham, quando necessário, uma ação extra (agarrar) no layout
  editável que já existe.

### 4.6 Conteúdo e compatibilidade online

- `content_hash` ganha `Content_Pack()` com manifesto por arquivo (`def`, fases, inimigos, itens, HUD, storyboards), o que
  entrega "qual arquivo divergiu" no Co-op online sem trabalho novo de protocolo.
- Rollback: acrescentar o estado do diretor, do pool de atores e dos itens ao `online_state` e ao `STATE_AUDIT.md`. Atores
  dormentes não entram no hash por quadro, só no de checkpoint.
- O desempenho online com muitos atores usa o mesmo delta e hash esparso feitos para o 4v4.

## 5. Etapas

Cada etapa termina com testes de host, build Android por checagem de sintaxe, atualização do `docs/beatemup/` e commit.
Nada só se prova em celular nesta branch: o roteiro de validação em aparelhos fica registrado a cada etapa, como no resto do projeto.

| # | Etapa | Entregável | Testes |
| --- | --- | --- | --- |
| 0 | Fundação | Flag `beu_active`, `GAME_MODE_BEATEMUP`, pasta `src/beu/`, `docs/beatemup/FORMAT.md` com o formato v0, leitor de `pack.def` e validador por linha de comando (`--beu-validate`). | Unidade do leitor de `pack.def` e das mensagens de erro. |
| 1 | Profundidade | `beu_depth`: colisão e empurrão em Z, desenho ordenado e sombra, controladores e triggers de Z, `beu_common.cns` mínimo (andar em Z). | Host: dois `Player` em memória com HitDef, acerto e erro por `z`; ordenação de desenho. |
| 2 | Fase e câmera | `level.def` (seções, travas, limites), diretor, câmera por seção, aviso GO, fim de fase. Heróis sem inimigos ainda. | Host: leitor de `level.def` com casos inválidos; diretor avançando seções por expressão. |
| 3 | Inimigos | Spawn por onda, auditoria de índices, pool de atores, dormência, IA básica com fichas, `[BeatEmUp]` do inimigo, pontos e drops. | Host: determinismo (mesma semente, mesmos nascimentos e decisões), limites do pool, perf do hit loop com 30 atores. |
| 4 | Itens e armas | `.item`, props quebráveis, pegar, efeitos, armas corpo a corpo e arremessáveis, durabilidade. | Host: efeitos de item, regra de pegar com `z`, troca de `statebase`. |
| 5 | Fluxo | Menu de título, escolha de pacote e herói, cinemáticas, continue, resultados, HUD placeholder, vidas e drop-in local. | Host: máquina de fluxo; checagem de sintaxe Android. |
| 6 | Agarrões e chefes | Throws em Z, estados de agarrão e de ser agarrado, fases de chefe, barra de chefe. | Host: throw com alvo em Z diferente falha. |
| 7 | Co-op local até 4 | Entrada de P1..P4 (`P1,P3,P5,P7`), friendly fire opcional, câmera em grupo. | Host: câmera e fronteiras com 4 heróis. |
| 8 | Online | Estado do modo no rollback, manifesto do pacote, `STATE_AUDIT`, testes de desync forçado do diretor. | `rollback_tests`/`netplay_tests` com diretor e pool em estado. |
| 9 | Pacote de exemplo e docs | Pacote gerado por script com arte geométrica (sem direitos de terceiros), guia de autoria em português com um tutorial por tipo de conteúdo. | Pacote de exemplo carrega no validador e roda em teste automatizado de simulação. |

Ordem: 0 a 3 formam o "mínimo jogável" (herói, fase com rolagem, ondas de inimigos). A partir da etapa 4 o conteúdo cresce em
largura. As etapas 6 e 7 podem trocar de ordem.

## 6. Riscos e decisões em aberto

1. **Limite de índices (`players[65]`).** Dividir 56 posições entre atores e helpers pode ser apertado com efeitos de muitos
   helpers. Alternativa: subir `MUGEN_PLAYERS_ARRAY` para 129, com custo de memória, snapshots maiores e auditoria. A decidir na
   etapa 3, depois de medir o hit loop.
2. **Desempenho do hit loop e do rollback com 20 a 40 atores.** Mitigação já prevista: dormência, filtro por equipe e distância,
   snapshots delta existentes. Medir em PC antes de qualquer promessa de celular.
3. **Pos Z de personagens antigos.** Alguns CNS pré-1.0 leem `Pos Z` como "start z". O modo precisa de uma chave por pacote para
   mudar o significado sem quebrar o resto.
4. **Compatibilidade de nomes com o Ikemen GO.** Vale seguir, mas é preciso conferir a documentação antes de fixar o formato.
5. **Sem script (Lua) em jogo.** Mantém o rollback simples, mas limita autores avançados. Reavaliar depois da etapa 8.
6. **Arte e direitos.** O repositório não terá arte de terceiros. O pacote de exemplo usa formas simples geradas por script.
7. **Tamanho do formato.** O risco maior é inchaço: listas de ações de evento e de campos de IA devem ficar pequenas e
   versionadas (`beuversion`), com mensagens claras quando algo for desconhecido.
8. **Mobile.** Tela pequena e muitos inimigos pedem teste de legibilidade. O Smart Fit já cobre o enquadramento, mas as
   regras de câmera de seção precisam respeitar o formato de tela escolhido.

## 7. O que não entra agora

Editor de fases ou de pacotes; Lua em jogo; HUD detalhado e animado; modos extras (Destruction, versus entre heróis);
loja, progressão persistente e conquistas; pacote de arte real.
