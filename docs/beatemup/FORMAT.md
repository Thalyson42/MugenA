# Beat 'em up: formato de conteúdo (v0, em construção)

Este arquivo descreve o que o motor **já lê**. O plano completo está em [PLAN.md](PLAN.md). Cada etapa acrescenta aqui os
arquivos que passa a ler. Versão do formato: `beuversion = 1`.

Estado: etapas 0 a 9. Para aprender a montar um pacote, comece pelo [GUIA (em inglês)](GUIDE.md). O jogo lê pacotes, fases, inimigos, itens, armas e props, e tem o fluxo do modo (menu, vidas, continues,
fim de fase). A HUD ainda é provisória.

**Nada disso foi visto rodando.** Os testes de host cobrem as regras e os ganchos com dados simulados. Não foi testado em
celular nem com a luta completa; o item do título só aparece se o `system.def` tiver `menu.itemname.beatemup` (os três
`system*.def` que acompanham o jogo já têm).

## Sintaxe comum

Igual à dos `.def` do MUGEN: grupos `[Nome]`, linhas `chave = valor`, comentários com `;`, valores opcionais entre aspas.
Nomes de grupos e de chaves ignoram maiúsculas. Uma chave pode se repetir quando o formato permite (`spawn = ...`).
Codificação UTF-8, com ou sem BOM. Linhas com mais de 1023 caracteres são cortadas.

Todos os caminhos são **relativos** e usam `/`. Caminho absoluto, letra de unidade, `\` e `..` são recusados (um pacote não
pode ler fora da pasta do jogo).

## Onde ficam os pacotes

```
<pasta do jogo>/beatemup/<nome do pacote>/pack.def
```

Cada subpasta de `beatemup/` com um `pack.def` é um pacote. A lista é ordenada pelo nome da pasta.

## `pack.def`

```ini
[Info]
name = "Meu Pacote"        ; obrigatório
author = "Fulano"
version = 1.0
mugenversion = 1.1
beuversion = 1             ; versão do formato; sem ela vale 1 (com aviso). Maior que a do app = erro

[Players]                  ; ao menos um herói
hero1, stage=stages/rua.def
kfm
chars/kfm/kfm.def

[Levels]                   ; ao menos uma fase, numeradas de 1 sem falhas
1 = levels/1/level.def
2 = levels/2/level.def
cinematic.intro = cinematics/intro.def

[Rules]                    ; tudo opcional
lives = 3                  ; 1 a 99
continues = 3              ; 0 a 99
friendlyfire = 0           ; 0 ou 1
dropin = 1                 ; 0 ou 1
maxenemies = 8             ; 1 a 32, inimigos vivos ao mesmo tempo
life.mul = 100             ; 10 a 1000, porcentagem da vida dos inimigos

[Hud]
def = hud/hud.def          ; opcional; sem ele vale o HUD do fight.def
```

Limites: 32 heróis, 99 fases, 16 cinemáticas por pacote.

### Como as referências são resolvidas

| Tipo | Ordem de busca |
| --- | --- |
| Herói por nome (`kfm`) | `<pacote>/players/kfm/kfm.def`, `<pacote>/players/kfm.def`, `chars/kfm/kfm.def`, `chars/kfm.def` |
| Herói por caminho (`...def`) | `<pacote>/<caminho>`, `<pasta do jogo>/<caminho>` |
| Stage (`stage=`) | `<pacote>/<ref>`, `<pacote>/stages/<ref>`, `stages/<ref>`, `<pasta do jogo>/<ref>`. `default` não é conferido |
| Fases, cinemáticas, HUD | `<pacote>/<ref>`, `<pasta do jogo>/<ref>` |

Personagens em `.zip` ainda não são procurados.

### Mensagens de erro e aviso

Formato: `arquivo:linha: erro|aviso: texto`. Erros impedem o pacote de ser usado. Avisos não, mas costumam ser erro de
digitação: o validador sugere o nome certo ("quis dizer lives?").

## Validador

Programa de linha de comando (`tools/beu/beu_validate.c`), feito para rodar no PC antes de copiar o pacote para o celular. Usa
o mesmo código do jogo.

```
cmake -S tests/beu -B build/beu-tests -G Ninja && cmake --build build/beu-tests
build/beu-tests/beu_validate <pasta do jogo>                 # todos os pacotes
build/beu-tests/beu_validate <pasta do jogo> <pasta do pacote>
```

Sai com código 1 se houver erro. Além do `pack.def`, lê cada `level.def` do pacote (ver "Fases") e confere os arquivos que ele cita.
Dentro do jogo, os pacotes são lidos pelo motor (etapa 5), pelas mesmas funções, com a listagem de pastas feita pelo
resolvedor de caminhos do motor (nomes sem diferença de maiúsculas).


## Profundidade (eixo Z), etapa 1

O cenário é uma **faixa de chão** em que o personagem anda também para dentro e para fora da tela, como num beat 'em up.

- `z` cresce em direção à câmera. `z = 0` é a linha do chão do cenário (`zoffset`). Um ponto na profundidade `z` é desenhado
  `z * zscale` abaixo dessa linha.
- Um cenário sem `[BeatEmUp]` é uma faixa de largura zero: todos ficam em `z = 0` e a luta é idêntica à de um cenário 2D comum
  (inclusive o cenário de treino de 1280x720 de teste).

### Cenário (`stage.def`)

```ini
[BeatEmUp]
zmin = -60          ; borda de trás (mais alto na tela), em unidades do cenário
zmax = 40           ; borda da frente
zscale = 0.5        ; pixels de tela por unidade de z (padrão 1; 0 a 10)
scale.far = 0.8     ; escala do sprite em zmin (perspectiva; padrão 1)
scale.near = 1.1    ; escala em zmax (padrão 1)
bodydepth = 12      ; meia profundidade de um corpo, para empurrar (padrão 12)

[Walk 1]            ; trecho mais estreito ou deslocado em x: escadas, portas, ruas que se abrem
x0 = 300            ; vale a última região que contém o x do personagem
x1 = 700
zmin = -20
zmax = 20

[PlayerInfo]
p1startz = 10       ; chaves nativas do motor: z inicial de P1 a P4 (inteiros, unidades do cenário)
```

Até 16 regiões `[Walk]`. Ao carregar o cenário o motor avisa no log quando duas regiões vizinhas não têm faixa de z em comum (quem passa de
uma para a outra seria empurrado de repente). Fora de todas as regiões vale a faixa do cenário. Erros e chaves desconhecidas
saem no log como `BeatEmUp: arquivo:linha: ...`.

### Personagem: o que o motor já lia e agora usa

| Chave / trigger | Uso no modo |
| --- | --- |
| `[Size] attack.z.width = front, back` | Profundidade do ataque. Um golpe em `z` acerta quem estiver em `[z - back, z + front]` (front = lado da câmera). Vale para HitDef, ReversalDef e projéteis (que voam na faixa onde foram disparados). Padrão do motor: 4. |
| `[Velocity] walk.up`, `walk.down`, `run.up`, `run.down` | Já lidas; ficam disponíveis como `const(velocity.walk.up.x)` etc. nos estados. |
| `PosSet / PosAdd / VelSet / VelAdd / VelMul` com `z =` | Funcionam no modo. Em personagens 1.1 o motor ignorava `z`. |
| Triggers `Pos Z`, `Vel Z`, `P2Dist Z`, `P2BodyDist Z`, `ParentDist Z`, `RootDist Z` | Aceitos no modo para personagens 1.1 (antes eram erro de leitura). Em unidades do personagem. |

Fora do modo nada disso muda: `z` continua sendo ignorado nos controladores e recusado nos triggers.

### Regras de profundidade

- O `z` do personagem é mantido dentro da faixa do cenário no `x` dele, a cada tique.
- O atrito do chão (`movement.stand.friction`, `crouch.friction`) também freia o movimento em z (physics S e C). No ar o z
  continua, como o x.
- Acertar exige estar na faixa do ataque. Empurrar exige `|z1 - z2| <= bodydepth * 2`. Projétil contra projétil usa a
  mesma regra de empurrar.
- Desenho: os personagens são desenhados do fundo para a frente (z crescente, empate pela ordem de índice). A sombra acompanha
  a linha do chão da profundidade do personagem. Projéteis seguem a mesma conta.
- Início: `p<n>startz` do `[PlayerInfo]` (P1 a P4), limitado à faixa.

### Estados comuns do modo: `data/MugenA/beu_common.cns`

Carregado só no modo, depois dos estados do personagem e antes do `common1.cns`: o que o personagem define vence, e o arquivo vence
o `common1.cns`. Números 6900 a 6999 são reservados. Há os estados **6950 a 6952** (vítima de agarrão, ver "Agarrões") e o **6900** (andar em 8 direções, usando
`holdfwd/holdback/holdup/holddown` do `.cmd`). O personagem entra nele a partir do estado -1; o trecho está no comentário do arquivo.
Sem `walk.up/down` o personagem anda em profundidade a 60% da velocidade para frente.

Um personagem MUGEN comum **não** anda em profundidade sozinho: o `.cmd` dele usa cima para pular e baixo para agachar.
Precisa do trecho acima no estado -1.

### Limites desta etapa

- A profundidade do corpo é a mesma para todos (`bodydepth` do cenário). Não há `[Size]` de profundidade por personagem.
- A profundidade do ataque é por personagem, não por HitDef.
- Explods e helpers: o helper herda a lógica normal (z próprio); Explod não é deslocado pela profundidade.
- A câmera não segue z. Cenários 3D não usam a faixa.
- Ainda não há empurrão entre personagens do mesmo time (inimigos se sobrepõem até a IA da etapa 3 tratar disso).

## Fases (`level.def`), etapa 2

Uma fase é uma lista de **seções**. O diretor da fase decide, a cada quadro, qual seção está ativa, quais ondas começam, onde a
câmera pode ir e quando a seção termina. O arquivo é lido por `src/beu/beu_level.c`; todo erro sai como `arquivo:linha: error: texto`.

**Unidades.** Posições e limites do `level.def` usam as unidades do cenário da fase (as mesmas do `.def` do cenário, `localcoord`).
O motor converte para o jogo na hora de rodar. Valores decimais em condições são truncados.

```ini
[Level]
name = "Rua"
stage = stages/rua.def           ; obrigatório; cenário comum (com [BeatEmUp] se quiser profundidade)
bgm = music/rua.ogg              ; opcional
bgmvolume = 100                  ; 0 a 100
intro = cinematics/intro.def     ; opcionais (etapa 5)
outro = cinematics/fim.def
start.pos = 40, 0, 20            ; x, y, z do primeiro herói
scrollback = 1                   ; 0: a câmera nunca volta para a esquerda

[Section 1]
lock = 0                         ; 0 livre, 1 trava a câmera onde está até a seção terminar
bound = 0, 640                   ; limites visíveis da câmera (x0 < x1)
belt = -20, 20                   ; opcional: faixa z desta seção (lido; aplicado na etapa 3)
clear = NumEnemy = 0 && SectionTime > 60   ; opcional: condição de término
next = 2                         ; opcional: número da seção seguinte, 0 termina a fase (padrão: a seguinte no arquivo)
```

- Seção **sem trava** precisa de `bound` ou de `clear`. Sem `clear`, ela termina quando o herói mais à direita chega a `x1`.
- Seção **travada** sem `clear` termina quando `NumEnemy = 0 && WavesLeft = 0`.
- A câmera trava na posição em que está quando a seção começa (dentro de `bound`). Se `bound` for mais estreito que a tela, a tela
  fica centrada nele.
- O aviso **GO** (provisório, texto) pisca quando a seção é livre e não há inimigos nem ondas pendentes.

```ini
[Wave 2.1]                       ; o nome é <seção>.<n>
when = SectionTime = 0           ; opcional; sem ele a onda começa no primeiro quadro da seção
spawn = thug, 2, 0               ; inimigo, quantidade (1 a 32), ponto de nascimento (0 a 15); pode repetir (até 8)
delay = 30                       ; quadros entre aparições
from = right                     ; right, left, top, door:<id>, pos:x,y,z
drop = apple, 25                 ; item e chance (0 a 100)
event = aviso                    ; opcional: dispara o [Event aviso] quando a onda começa

[Prop 1]
def = props/barrel/barrel.def
pos = 300, 0, 10
drop = apple, 50

[Item 1]
item = turkey
pos = 500, 0, 5

[Event aviso]                    ; roda uma vez: por nome (onda) ou quando "when" for verdadeiro
when = Section = 2 && SectionTime = 3
do = message, 90, Cuidado!
do = lock, 1
```

Eventos valem para a fase toda: uma condição como `SectionTime = 3` seria verdadeira em qualquer seção, por isso inclua `Section = n`.

**Ações de `do =`** (lista fechada; até 8 por evento):

| Ação | Argumentos | Etapa 2 |
| --- | --- | --- |
| `lock` | `0` ou `1` | executa |
| `bound` | `x0, x1` | executa |
| `setvar` | `n, expressão` (n de 0 a 15) | executa |
| `message` | `quadros, texto` | executa (texto provisório na tela) |
| `endlevel` | | executa |
| `gameover` | | marca a fase como perdida (o fluxo vem na etapa 5) |
| `spawn` | `inimigo, quantidade[, from]` | executa (etapa 3) |
| `cinematic` | `caminho.def` | só registra no log (etapa 5) |
| `bgm` | `caminho[, volume]` | só registra no log (etapa 5) |
| `giveitem` | `item` | executa (etapa 4): todo herói vivo recebe o item na hora |
| `shake` | `amplitude, quadros` | só registra no log |
| `palfx` | `quadros, r, g, b` | só registra no log |

O que o motor ainda não executa aparece no log como `"nome" ainda nao e executado` (no máximo 8 linhas por fase).

### Condições

Sintaxe parecida com a do CNS: `||`, `&&`, `=` (igualdade, também `==`), `!=`, `<`, `>`, `<=`, `>=`, `+ - * / %`, `!`, `-`,
parênteses, `abs(a)`, `min(a,b)`, `max(a,b)`. Só inteiros; divisão por zero dá 0. Nomes (sem diferenciar maiúsculas):

| Nome | Valor |
| --- | --- |
| `SectionTime`, `LevelTime` | quadros desde o início da seção / da fase (0 no primeiro quadro) |
| `Section` | número da seção atual |
| `WavesLeft` | ondas da seção que ainda não começaram |
| `NumEnemy`, `NumEnemy(nome)` | inimigos vivos (todos / de um tipo) |
| `HeroCount` | heróis vivos |
| `HeroX`, `HeroXMin`, `HeroXMax` | x do herói mais à direita / mais à esquerda (`HeroXMax` = `HeroX`) |
| `CameraX` | x da borda esquerda da tela |
| `Var(n)` | variável da fase, n de 0 a 15 |

Nome desconhecido é erro, com sugestão (`SectionTim` → `SectionTime`). Não há `Random`: o diretor é determinístico por
construção, como o rollback vai exigir. Esta lista é própria do modo (não usa o compilador de expressões do motor, que precisa de
um personagem para resolver nomes); o plano original falava em `Expr_Compile`.

### Heróis, inimigos e limites

- **Heróis** são os personagens principais do lado 1; tudo do lado 2 conta como inimigo (`NumEnemy`). Nesta etapa o motor conta os
  personagens do lado 2 que já existam; os inimigos de verdade vêm na etapa 3.
- Heróis ficam dentro da tela. Em seção livre podem ir até onde a câmera pode ir (`x1`). `ScreenBound = 0` no personagem continua
  valendo, como no MUGEN.
- A câmera respeita os limites do cenário e os da seção; nunca os alarga.

### O que a etapa 2 não faz

- Não há como ligar o modo no jogo (menu na etapa 5): o código roda só em testes de host. A fase inicia quando o fluxo chamar
  `Beu_Run_SetPending(caminho)` com o modo ligado.
- O fim da fase (`LEVEL CLEAR`) e o `gameover` são expostos (`Beu_Run_LevelDone`, `Beu_Run_GameOver`), mas o ciclo de rounds
  (timer, KO, anúncios) ainda não foi trocado pelo do modo: isso é a etapa 5.
- `belt` por seção, `start.pos`, props e itens são lidos e validados; ainda não são usados.
- Os nomes de inimigos em `spawn` passam a ser conferidos na etapa 3 (ver "Inimigos").

## Inimigos, etapa 3

Um inimigo é um personagem MUGEN comum. O nome usado em `spawn = nome, ...` é procurado, nesta ordem, em
`<pacote>/enemies/<nome>/<nome>.def`, `<pacote>/enemies/<nome>.def`, `chars/<nome>/<nome>.def` e `chars/<nome>.def`. O `.def`
pode ter uma seção opcional; sem ela valem os padrões.

```ini
[BeatEmUp]
type = enemy                     ; enemy (padrão), boss, player, prop
name = "Chefe"                   ; nome exibido (padrão: o do personagem)
score = 100                      ; pontos ao ser derrotado
aggression = 50                  ; 0 a 100: ataca mais cedo e mais vezes
attack.range = 30, 12            ; x, z (em unidades de 320 de largura) de onde ele ataca
token = 1                        ; 1: só ataca com uma ficha de ataque (padrão; 0 em props)
drop = apple, 25                 ; item e chance em % (etapa 4); o drop da onda vale no lugar do do inimigo
lifebar = small                  ; small, boss, none (ver "Chefes", etapa 6)
attack = a                       ; botão do ataque normal (etapa 6)
grab = b, 30                     ; botão e chance (%) do agarrão do inimigo (etapa 6)
spawn.anim = 5000                ; animação ao chegar (ainda não executada)
```

Chave desconhecida é aviso (com sugestão); valor inválido é erro, com arquivo e linha. `beu_validate` confere todos os
inimigos citados em `spawn` (ondas e eventos).

**Como o inimigo age.** O cérebro do modo só decide quais teclas ele segura; o `.cmd` e os estados do personagem fazem o resto.
Ele anda até o herói mais perto (x e z), e quando está dentro de `attack.range` pede uma ficha. Com a ficha, segura o botão
**A** por 2 quadros, espera voltar a ter controle, recua um pouco e recomeça. Sem ficha, rodeia: mantém uma distância um pouco
maior e se desloca em z. Só 2 inimigos atacam ao mesmo tempo (as outras fichas ficam livres).

Para o inimigo se mover o personagem precisa dos mesmos comandos do herói: `holdfwd`, `holdback`, `holdup`, `holddown` e um
`ChangeState` para o estado 6900 no `-1` (ver "Profundidade"), além de um comando de ataque no botão **A**.

**Cima e baixo no modo.** Com o modo ligado, segurar cima ou baixo **não pula nem agacha** mais (o motor fazia isso sozinho, o
que impediria andar em profundidade). Pular e agachar viram comandos de botão no `.cmd` do personagem.

**Nascimento.** `from` decide o lado: `right` e `left` aparecem 30 unidades fora da borda da tela, `top` cai de cima, `pos:x,y,z`
usa o ponto dado (unidades do cenário). `door:<id>` ainda não existe e usa `right` (avisa uma vez no log). O ponto (0 a 15) escolhe
a faixa em z: `0` sorteia dentro da faixa do cenário e `1` a `15` distribuem de `zmin` a `zmax`. Há um pequeno deslocamento
aleatório (determinístico) para o grupo não nascer empilhado. `delay` na onda é o intervalo, em quadros, entre um e outro.

**Limites.** No máximo `maxenemies` inimigos vivos (padrão 6, de 1 a 16; a regra do pacote só chega na etapa 5) e 28 atores no
total. Os atores ocupam os slots do topo da faixa de helpers (de `player_slots` para baixo) e `Helper_Create` não os usa; ficam
sempre 4 slots para helpers. Se não couber, a fase não roda e o log diz quantos cabem (aumente `HelperMax`).

**Derrota.** Com vida 0 o inimigo soma o `score`, fica no chão 90 quadros e sai; o slot volta a ficar livre para o próximo. Um
inimigo derrotado não conta em `NumEnemy`; os que ainda vão nascer contam, para a seção não terminar antes da hora.

**Ainda não feito na etapa 3:** `spawn.anim`, `door:<id>`, barra de vida (etapa 5), `life_mul` do pacote,
perfis de IA, triggers novos para o `.cns`, estado dormente. Inimigos fora da tela continuam rodando.

## Itens, armas e props, etapa 4

### Itens (`items/<nome>.item`)

Um item é um arquivo de texto em `<pacote>/items/<nome>.item`. Ele aponta para um **prop**, que é o que se vê no chão (um
personagem MUGEN comum, só com a animação 0), e diz o que acontece ao pegar. `beu_validate` confere o arquivo, o prop e os
valores, com arquivo e linha.

```ini
[Item]
name = "Maca"                    ; nome exibido
prop = props/apple/apple.def     ; aparência (caminho no pacote ou na pasta do jogo); padrão: props/<nome>/<nome>.def
pickup = walk                    ; walk (encostar, no chão), button (encostar + botão), auto (encostar, até no ar)
pickup.button = b                ; a, b, c, x, y, z (padrão b); só vale com pickup = button
pickup.range = 24, 12            ; alcance x, z em unidades de 320 de largura
sound = 3, 0                     ; grupo, número no fight.snd (opcional)
lifetime = 600                   ; quadros no chão depois de solto; 0 = fica para sempre (padrão). Pisca no último segundo e meio

[Effect]
life = +30                       ; soma à vida do herói (nunca abaixo de 1 nem acima do máximo)
power = 0                        ; soma à barra de poder
score = 50                       ; pontos
lives = 1                        ; vidas extras (0 a 9; o fluxo da etapa 5 as gasta)

[Weapon]                         ; só em armas
type = melee                     ; melee, throwable, ranged
id = 7                           ; o que o trigger WeaponID devolve (padrão: o número do item na fase)
statebase = 6000                 ; estado em que o herói entra ao pegar a arma (opcional)
break.state = 6090               ; estado em que o herói entra quando a arma quebra (opcional)
durability = 12                  ; golpes que ela aguenta; 0 = nunca quebra (padrão)
throw.vel = 6, -3, 0             ; velocidade do arremesso (x para a frente, y, z; unidades de 320 por quadro)
throw.state = 100                ; estado do próprio objeto enquanto voa (o HitDef dele fica aí); opcional
```

O nome do item é procurado em `<pacote>/items/<nome>.item` (ou `<nome>/<nome>.item`). Itens entram na fase por `[Item n]`, por
`drop`, por `do = giveitem` e pelo `drop` de inimigos e props. Chave desconhecida é aviso; valor inválido, erro.

**Regra de pegar.** O herói pega o item quando está dentro de `pickup.range` em x **e** em z (ele precisa estar na mesma faixa),
vivo e fora de um golpe sofrido. `walk` e `button` exigem o herói no chão; `button` também exige o botão ter sido apertado nesse
quadro; `auto` vale no ar. Um item que voa (arma arremessada) não pode ser pego.

**Itens no mundo.** Cada item é um personagem em um slot reservado (logo abaixo dos slots dos inimigos), **neutro** (`teamside 0`):
golpe nenhum o atinge e ninguém o empurra. No máximo 24 objetos (itens e props) por fase; cada tipo de item tem os seus itens
da fase mais 3 reservas (no máximo 6 por tipo). Se um drop encontra o tipo cheio, o mais antigo é reaproveitado.

### Armas

O herói guarda no máximo uma arma. Pegar outra troca: a antiga cai aos pés dele com a durabilidade que tinha, e não pode ser
pega de volta por ele até ele se afastar. A arma é do herói, então o `.cns` dele decide o que fazer. O motor oferece:

| Trigger | Valor |
| --- | --- |
| `WeaponID` | `id` da arma segurada, 0 sem arma (e fora do modo) |
| `WeaponType` | 0 nenhuma, 1 melee, 2 throwable, 3 ranged |
| `WeaponDurability` | golpes restantes (0 sem arma ou arma que não quebra) |

| Controlador | O que faz |
| --- | --- |
| `WeaponDrop` | larga a arma aos pés do herói |
| `WeaponThrow` | arremessa a arma para a frente |
| `WeaponBreak` | a arma some na hora e o herói entra em `break.state` |

Os três controladores não têm parâmetros. O desgaste é automático: cada golpe do herói (ou de um helper dele) que acerta tira 1
de durabilidade, e ao chegar a 0 a arma quebra e o herói entra em `break.state`. Uma `statebase` e um `break.state` nulos
(`-1`, o padrão) deixam o `.cns` reagir só pelos triggers.

**Arremesso.** A arma sai à frente do herói. Enquanto voa o objeto é do **time 1**, então o `HitDef` que o autor puser no estado
`throw.state` do próprio item acerta inimigos. Sem `throw.state` ela faz só um arco simples, sem dano. Quando chega ao chão (ou
passa de 150 quadros) volta a ser um item neutro, pode ser pega de novo e a durabilidade que restava é mantida.

### Props quebráveis

`[Prop n]` da fase põe um personagem no cenário (`def = barril`, procurado em `<pacote>/props/<nome>/<nome>.def`, depois
`chars/`). Props são do **time 2**: os golpes dos heróis os atingem como atingem inimigos, a vida vem do `.cns` deles. Não contam em
`NumEnemy`. O `.def` do prop pode ter `[BeatEmUp]` com `score` e `drop` (o `drop = item, chance` do `[Prop n]` da fase vale no lugar).
Ao chegar a vida 0 o prop soma o `score`, solta o item (se a chance deixar) e some depois de 60 quadros.

### Drops de inimigos

Ao ser derrotado o inimigo solta o `drop` da **onda** que o criou; sem ele, o `drop` do `[BeatEmUp]` dele. O sorteio usa um gerador
determinístico (só inteiros). O item aparece onde o inimigo caiu, no chão.

### Limites desta etapa

- Heróis, inimigos e objetos ainda disputam a mesma faixa de slots dos helpers: a soma de atores e objetos precisa caber (a fase
  avisa quantos cabem; aumente `HelperMax`).
- Os props são empurrados pelos heróis como qualquer personagem do time 2 (não há massa).
- `anim.prefix` do plano não foi feito: a troca de animações ao empunhar fica por conta do `.cns` (use `WeaponID`).
- Nada disso foi testado em um jogo de verdade nem em aparelho; só testes de host e o parser real de estados.
- Pontos: `Beu_Actors_Score()` (inimigos) e `Beu_World_Score()` (itens e props) estão separados; o HUD e o fluxo (etapa 5) os somam.

## Agarrões e chefes, etapa 6

### Agarrões (throws)

Um agarrão é um agarrão comum do MUGEN: um `HitDef` com atributo de throw (`attr = S, NT`, `p1stateno`, `p2stateno`, ...), mais
`TargetBind`, `TargetLifeAdd`, `TargetState` e `TargetVelSet` nos estados de quem agarra. O que o modo muda:

- **Mesma faixa.** Um golpe comum acerta quem está na profundidade do ataque (`attack.z.width`). Um agarrão exige isso **e** que os
  corpos se sobreponham em z (`|z1 - z2| <= bodydepth * 2`): não se agarra quem está em outra faixa.
- **Preso fica na faixa de quem prende.** Enquanto o `TargetBind` vale, o alvo assume o z de quem agarra (e a velocidade, z incluído).
  `BindToTarget` faz o inverso: quem se prende vai para o z do alvo.
- **`TargetVelSet` e `TargetVelAdd` aceitam `z =`** (no modo), para arremessar o alvo também em profundidade.
- Um agarrão entre dois heróis ou dois inimigos segue as regras de time do `HitDef` (`affectteam`), como sempre.

**Estados da vítima** em `beu_common.cns` (6950 a 6952), para quem não quer escrever os seus. Usam as animações de dano que todo
personagem MUGEN já tem (5000, 5030 ou 5020, 5170) e caem em 5000 se faltarem:

| Estado | Para quê |
| --- | --- |
| `6950` preso | `p2stateno = 6950` no `HitDef` do agarrão. Sem controle; se ninguém solta, sai sozinho depois de 180 quadros. Vida 0 vai para 5150. |
| `6951` arremessado | `TargetState = 6951` e `TargetVelSet x, y, z`. No ar, com a gravidade do personagem; pousa em 6952. |
| `6952` caído | Fica deitado 40 quadros e levanta (5120); sem vida, 5150. |

Receita mínima de quem agarra (os números de estado e de animação são do autor):

```ini
[Statedef 800]                       ; agarrar
type = S
movetype = A
physics = S
anim = 800
[State 800, grab]
type = HitDef
trigger1 = Time = 0
attr = S, NT
hitflag = M
p2stateno = 6950
p2getp1state = 0
p1stateno = 801
guard.dist = 0
[State 801, hold]
type = TargetBind
trigger1 = 1
pos = 22, 0
[State 801, hit]
type = TargetLifeAdd
trigger1 = AnimElem = 3
value = -40
[State 801, throw]
type = TargetState
trigger1 = AnimElem = 5
value = 6951
[State 801, throw vel]
type = TargetVelSet
trigger1 = AnimElem = 5
x = 7
y = -6
z = 0
```

### Inimigos que agarram

No `[BeatEmUp]` do inimigo:

```ini
attack = a                      ; botão do ataque normal: a, b, c, x, y ou z (padrão a)
grab = b, 30                    ; botão do agarrão e chance (padrão: nenhum agarrão; a chance, quando só o botão é dado, é 100)
```

Ao decidir atacar, o cérebro faz um agarrão com a `chance` % **se** estiver a menos de dois terços do alcance em x (`attack.range`);
senão faz o ataque normal. O inimigo segura o botão por 2 quadros; o `.cmd` e os estados do personagem fazem o resto (o agarrão do
inimigo é um throw comum e precisa de um comando nesse botão).

### Chefes

Um chefe é um inimigo com `type = boss`: o `lifebar` dele passa a ser `boss` e o `token` continua 1 (use `token = 0` se ele
deve atacar sem esperar ficha). As fases do chefe ficam no `.cns` dele (`Life < metade` e semelhantes), como em qualquer personagem.
Para marcar o fim da fase, use um evento com `NumEnemy(nome) = 0` e `endlevel`/`cinematic`, como antes.

**Barras de vida** (provisórias, desenhadas pelo modo, no alto da tela, centralizadas):

- `lifebar = boss`: barra larga e vermelha com o nome, enquanto o chefe está em campo.
- `lifebar = small` (padrão dos inimigos): barra pequena laranja do **último inimigo acertado**, por 3 segundos.
- `lifebar = none`: sem barra.
- O nome é o `name` do `[BeatEmUp]`, ou o `displayname` do personagem.

Limites desta etapa:

- Não há "estado de chefe" no motor: nada de fase de vida embutida, intro de chefe ou música de chefe (o `bgm` ainda só vai ao log).
- A barra de vida do herói continua a da luta do motor.
- Agarrões de herói dependem do `.cmd` e dos estados do próprio personagem; não há botão de agarrar nos estados comuns.
- Nada disso rodou em jogo: só testes de host (regras de z, cérebro, leitura do `.def`, barras e botões do inimigo) e a leitura dos
  estados de `beu_common.cns` pelo parser real.

## Fluxo do modo, etapa 5

No título, o item **Beat Em Up** (chave `menu.itemname.beatemup` em `[Title Info]`; vazio = escondido) leva a:

1. **Pacote:** lista as pastas `beatemup/<nome>/` que têm `pack.def`. Sem nenhuma, a tela explica onde colocar. O pacote
   escolhido é validado (`Beu_Pack_Validate`); com erros, a primeira mensagem aparece na tela e todas vão para o log do jogo.
2. **Jogadores e heróis:** o herói do jogador 1, quantos jogadores (1 a 4) e o herói de cada um (ver "Co-op local", etapa 7).
3. **Fases em sequência.** Cada fase é uma partida comum do motor: o herói contra uma cópia de si mesmo que o modo desliga
   (o motor exige dois times), um round só, sem tela de versus. O cenário vem do `stage` do `level.def`. O fim do round
   é decidido pela fase: ganha quando o diretor termina a fase, perde quando acaba o `gameover` ou o herói cai.
   O caminho do herói precisa caber em 63 caracteres (limite da linha de comando do motor).

Regras do `[Rules]` do pacote em ação: `lives`, `continues`, `maxenemies` (no máximo 16 vivos) e `life.mul` (vida dos inimigos).
`friendlyfire` e `dropin` agem desde a etapa 7.

**Campanha** (`beu_flow.c`, puro, testado em `flow_tests`):

- Vencer a fase soma os pontos e as vidas extras pegas; mostra "Level N clear"; depois vem a próxima fase, ou "The end" na última.
- Herói derrotado perde uma vida e **a fase recomeça do início** (os pontos da tentativa perdida não contam). Não há reaparecer no lugar.
- Sem vidas: se houver continues, pergunta "Continue?" (gasta um continue e devolve as vidas iniciais); senão, "Game over".
- Sair pelo menu de pausa abandona a campanha (volta ao título ou ao menu de pacotes).

Estados do fluxo: `22` menu de pacote e herói, `23` prepara a fase e vai ao estado `11` (a partida). O `21` já é o online.
Não usa o `quick_vs` do motor (ele encerra o jogo ao fim da partida); chama `QuickVs_SetupTeams` direto.

HUD provisória: "LIVES n   SCORE n" no canto inferior esquerdo, além de "GO >>" e "LEVEL CLEAR".

Limites desta etapa, ditos com franqueza:

- Cinemáticas (`cinematic`, `intro`, `outro`), `bgm`, tremor e paleta de eventos ainda só vão para o log.
- A barra de vida do time 2 (a cópia do herói) pode aparecer na HUD de luta do motor; o "Round 1 / Fight" também.
- `[Hud]` do pacote ainda não é lido.
- Só host: a tela de menus, o fluxo no jogo e o item do título nunca rodaram em um aparelho.

## Co-op local, etapa 7

Até 4 heróis na mesma tela. No menu, depois do herói do jogador 1, vem **quantos jogadores** (1 a 4) e o herói de cada um
(todos escolhem na lista do pacote, na ordem, pelo controle do jogador 1; o mesmo herói pode repetir, com paleta diferente).

- **Times do motor.** Os heróis são um time "simul" do lado 1, com a numeração do próprio motor: jogadores 1, 3, 5 e 7. O oponente
  que a partida exige (jogador 2, cópia do primeiro herói) continua desligado pelo modo.
- **Controles.** Jogador 1: a linha de teclas/toque 1. Jogador 2: a linha 2 do motor. Jogadores 3 e 4: um **gamepad** cada
  (`AndroidPad_ExtraKeys`); o menu não deixa escolher 3 ou 4 jogadores sem o gamepad conectado.
- **`dropin = 1`** (padrão do pacote): só o jogador 1 começa; os outros ficam fora até apertarem **A** (a tela mostra
  "P2 PRESS A"). Entram ao lado do primeiro herói ainda de pé, na mesma faixa de z, com a vida cheia, e **não gastam vida**.
  **`dropin = 0`**: todos os escolhidos começam juntos.
- **Câmera.** Já seguia os jogadores das pontas (etapa 2); quem não entrou não conta. As fronteiras e a trava de seção valem para todos.
- **`friendlyfire = 1`:** os heróis se acertam. Vale para golpes e agarrões diretos; **projéteis e helpers não** (não passaram pelo mesmo teste).
- **Vidas, pontos e continues são do grupo.** Um herói caído enquanto os outros vivem fica caído até o fim da fase. A fase só é
  perdida (gasta uma vida e recomeça) quando todos os heróis em campo caem.

Limites desta etapa:

- Não há reaparecer no lugar: um herói caído não volta antes do fim da fase, nem apertando A.
- Quem entra com A não escolhe herói na hora; usa o que foi escolhido no menu.
- Os jogadores 3 e 4 só jogam com gamepad; o teclado físico só tem as duas linhas do motor.
- A barra de vida dos heróis é a da luta do motor, que pode não mostrar os heróis 3 e 4 (não verifiquei na tela); a HUD própria do modo ainda não os desenha.
- O custo de 4 heróis e vários inimigos ao mesmo tempo não foi medido (nada rodou em aparelho). A montagem dos times com 3 ou 4
  heróis (`BuildTeams`) só foi conferida por compilação: os testes de host cobrem as entradas, o drop-in e o fogo amigo.

## Online com rollback, etapa 8

O estado do modo entra no rollback do motor (`src/online_state.c`). Esta etapa cobre **o estado e a conferência de conteúdo**; o
caminho para criar uma partida online escolhendo pacote, fase e heróis **não** existe ainda (ver limites).

**O que entra no snapshot, no hash e na recuperação.** Os corpos de heróis, inimigos, itens e props já são slots de `Player` e
viajam com o snapshot normal. O que o modo guarda em variáveis próprias vai num bloco à parte, escrito por um único visitante
(`beu_io.[ch]`, usado por `beu_state.[ch]`): o **diretor** (seção, tempos, variáveis, ondas e eventos já disparados), o **pool de
inimigos** (fila de nascimentos, cérebros, fichas de ataque, gerador de sorteio), o **mundo** (itens, props, armas no ar,
o que cada herói segura, gerador de sorteio) e os contadores da fase (pontos, mensagem, câmera travada, resultado). Cada campo
passa por uma chamada que grava em bytes little-endian, então o mesmo código serve para gravar, ler, calcular o hash e medir o
tamanho: um campo gravado é sempre também lido e incluído no hash.

- Só age com `Beu_Run_Active()`. Com o modo desligado, snapshot, hash e palavras de recuperação são exatamente os do jogo de luta.
- Com o modo ligado o hash passa a incluir **`pos.z` e `vel.z`** de todos os jogadores (o jogo de luta não tem profundidade), e a
  recuperação (resync) leva essas duas coordenadas e os bytes do bloco do modo.
- Ao carregar, o bloco é conferido **antes** de aplicar (valores fora da faixa, tamanho, versão e layout: número de seções, de
  slots, de tipos e de heróis diferentes do local recusam o bloco). Um snapshot do jogo de luta não carrega no modo e vice-versa.
- Os cérebros dos inimigos, a fila e as fichas são só inteiros e sorteio com semente fixa (`0x2545F491` e `0x1B873593`), sem
  `rand()` nem relógio, então os dois aparelhos chegam ao mesmo estado com as mesmas entradas.

**Co-op online.** Com sessão online ativa, o drop-in por botão fica desligado (o botão local não é visto pelos dois aparelhos):
todos os heróis escolhidos começam em campo, e quem comanda cada um é a camada online.

**Manifesto do pacote (`Content_Pack`, `src/beu/beu_content.[ch]`).** Um item por arquivo do pacote que a simulação lê:
`pack.def`, fases, definições e scripts de inimigos, itens e props (`.def .item .cns .cmd .air .st .level .txt`). A lista é
ordenada pelo caminho dentro do pacote (minúsculo), então não depende da pasta nem da ordem do sistema de arquivos. Música, mídia
de cinematics e imagens (`.sff`, `.ogg`...) não entram: não mudam o que acontece. Quando o conteúdo difere, `Cd_Describe` diz
qual arquivo ("thug.cns (enemies/thug/thug.cns): conteudo diferente"). Pacote sem `pack.def` conta como ausente.

Limites desta etapa (nada disto rodou em aparelho nem em partida real; só testes de host):

- **Não há lobby online do modo.** Falta o protocolo para o anfitrião escolher pacote, fase e heróis, e a troca do manifesto do
  pacote no aperto de mão (`Content_Pack` existe e é testada, mas nada a chama ainda). Sem isso, o modo não é jogado online.
- O manifesto tem no máximo 48 itens; acima disso os últimos viram "outros" (a soma ainda muda, mas o nome do arquivo não aparece).
  Inimigos que o pacote pega de `chars/` não estão na lista do pacote; valeria conferi-los com `Content_Character`.
- A recuperação (resync) leva até 24 KB do bloco do modo; o bloco atual tem cerca de 5,9 KB (5868 bytes no teste).
- Heróis 3 e 4 por gamepad online dependem de como a camada online distribui as entradas; não foi tratado aqui.
- O custo extra de salvar/hashear o bloco por quadro não foi medido (o bloco é pequeno; o corpo dos atores é o que pesa).
- `beu_io` não conserta um estado inconsistente: se dois aparelhos divergirem, o hash de checkpoint acusa e o resync copia o do anfitrião.

Testes: `tests/beu/test_io.c` (`io_tests`: bytes, ida e volta, hash, faixas, layout), `tests/beu/test_content.c`
(`content_tests`: manifesto), `tests/simul/test_beu_state.c` (`beu_state_tests`: snapshot no meio da fase, replay idêntico com o
mesmo estado dos corpos, **desync forçado**: um bit mudado em cada byte do bloco sempre muda o hash ou é recusado) e as
verificações novas em `tests/simul/test_online_state.c` (ganchos do modo, hash com z, recuperação).

## Pacote de exemplo e guia, etapa 9

- **Guia de autoria (inglês):** [GUIDE.md](GUIDE.md), um tutorial por tipo de conteúdo (pacote, cenário, fase, herói, inimigo e
  chefe, itens, props, cinemática), com trechos tirados do pacote de exemplo.
- **Pacote de exemplo:** `python3 tools/beu/make_sample_pack.py <pasta do jogo>` escreve `<pasta do jogo>/beatemup/sample/`
  (2 fases, 1 herói, o inimigo `thug`, o chefe `bruiser`, barril, maçã, taco, cenário de rua, cinemática). Arte geométrica de
  propósito; a saída é determinística e **não** vai para o repositório.
- **Conferência dos binários:** `tools/beu/check_sample_pack.py <pasta do jogo>` (SFF v1, PCX, SND/WAV, animações, referências
  dos `.def`). Precisa de Python 3 e Pillow. É independente do leitor do motor.
- **Testes** (CMake de `tests/beu` e `tests/simul`, com Python): `sample_pack_make` e `sample_pack_validate` (o validador sem erros nem avisos),
  `cns_sample_tests` (o parser real de estados lê os `.cns`/`.cmd` do pacote), `beu_sample_tests` (simulação automática das
  duas fases com um herói roteirizado: fim de fase, inimigos derrotados, props quebrados, cura, pontos, chefe com barra, e duas
  execuções com o mesmo hash por quadro).

Limites, ditos com franqueza:

- O pacote nunca foi carregado pelo jogo de verdade nem em aparelho. A simulação usa funções de jogador falsas: os inimigos andam
  em direção ao herói pelo teste, e nenhum estado MUGEN é executado.
- O leitor real de SFF do motor só foi exercitado em parte (cabeçalho e PCX, não a paleta); por isso existe o conferidor em Python.
- Cinemática, música, tremor e paleta de eventos continuam sem execução; `[Hud]` não é lido.
- O pacote de exemplo não vem dentro do aplicativo: é gerado e copiado para a pasta do jogo.

## Código

| Arquivo | Função |
| --- | --- |
| `src/beu/beu.[ch]` | Chave do modo (`Beu_IsActive`). Os ganchos no motor só agem com ela ligada. |
| `src/beu/beu_diag.[ch]` | Lista de erros e avisos com arquivo e linha. |
| `src/beu/beu_ini.[ch]` | Leitor de INI com número de linha, números estritos e sugestão de nomes. |
| `src/beu/beu_fs.h`, `beu_fs_stdio.c` | Acesso a arquivos por interface (o jogo terá a sua; o validador e os testes usam `stdio`). |
| `src/beu/beu_pack.[ch]` | `pack.def`: leitura, resolução de referências, validação e varredura. |
| `src/beu/beu_depth.[ch]` | Regras puras de profundidade: faixa por x, escala, alcance do golpe, ordem de desenho, leitura do `[BeatEmUp]`. |
| `src/beu/beu_engine.[ch]` | Ligação com o motor (Player, Stage): carga do cenário, limite de z, atrito, acerto, empurrão, ordem, z inicial. |
| `src/beu/beu_expr.[ch]` | Condições do `level.def` (avaliador próprio, inteiro e determinístico). |
| `src/beu/beu_level.[ch]` | `level.def`: leitura, validação com arquivo e linha, conferência dos arquivos citados. |
| `src/beu/beu_director.[ch]` | Diretor da fase: seções, ondas, eventos, limites da câmera, GO. Estado só com inteiros (pronto para o rollback). |
| `src/beu/beu_enemy.[ch]` | Seção `[BeatEmUp]` do inimigo e a busca do `.def` pelo nome. |
| `src/beu/beu_ai.[ch]` | Cérebro do inimigo e fichas de ataque (puro, só inteiros). |
| `src/beu/beu_pool.[ch]` | Pool: fila de nascimentos, limite de vivos, slots por tipo, sorteio determinístico (estado POD). |
| `src/beu/beu_actor.[ch]` | Atores no jogo: carrega os inimigos, slots reservados, nascimento, teclas do cérebro, remoção. |
| `src/beu/beu_item.[ch]` | `.item`, regra de pegar, efeitos, desgaste de arma e contabilidade dos objetos do chão (puro, só inteiros). |
| `src/beu/beu_world.[ch]` | Itens e props no jogo: slots reservados, pegar, arma do herói, arremesso, props quebráveis, drops, triggers e controladores de arma. |
| `src/beu/beu_run.[ch]` | Fase rodando no jogo: lê o arquivo pelo motor, alimenta o diretor, limites da câmera e dos heróis, HUD provisório. |
| `src/beu/beu_flow.[ch]` | Campanha: vidas, continues, pontos, qual fase vem depois (puro, só inteiros). |
| `src/beu/beu_menu.[ch]` | Telas de pacote/herói/resultados e a ligação com o fluxo do jogo (estados 22 e 23, depois da partida). |
| `src/beu/beu_io.[ch]` | Visitante de estado: grava, lê, calcula o hash e mede o tamanho do estado do modo (bytes little-endian, faixas conferidas). |
| `src/beu/beu_state.[ch]` | Bloco de estado do modo para o rollback e o gancho em `online_state.c`. |
| `src/beu/beu_content.[ch]` | Manifesto dos arquivos do pacote para a conferência de conteúdo online. |
| `data/MugenA/beu_common.cns` | Estados comuns do modo. |
| `src/select.h`, `src/title.[ch]`, `src/motif.c` | `GAME_MODE_BEATEMUP = 9`; item de título `TITLE_ITEM_BEATEMUP` (só Android, opt-in). |

Testes: `tests/beu/test_beu.c` (`beu_tests`), `tests/beu/test_depth.c` (`depth_tests`), `tests/simul/test_beu_engine.c` (código real de `beu_engine.c` sobre `Player` em memória) e `tests/simul/test_cns.c` (o parser real de estados lendo `beu_common.cns`), `tests/beu/test_level.c` (`level_tests`: condições, `level.def` com casos inválidos, diretor) e `tests/simul/test_beu_run.c` e `test_beu_actor.c` (código real de `beu_run.c` e `beu_actor.c` sobre `Player` em memória, com as funções de jogador do motor trocadas por `beu_stubs.c`) e `tests/beu/test_actors.c` (`actor_tests`: seção do inimigo, cérebro, fichas, pool), `tests/beu/test_items.c` (`item_tests`: `.item`, regra de pegar, armas, objetos do chão) e `tests/beu/test_flow.c` (`flow_tests`: campanha) e `tests/simul/test_beu_state.c` (`beu_state_tests`: estado do modo no rollback) e `tests/simul/test_beu_world.c` (`beu_world_tests`: código real de `beu_world.c` sobre `Player` em memória; `test_cns.c` também lê `tests/simul/data/weapon.cns` com os triggers e controladores de arma).
