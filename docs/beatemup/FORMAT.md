# Beat 'em up: formato de conteúdo (v0, em construção)

Este arquivo descreve o que o motor **já lê**. O plano completo está em [PLAN.md](PLAN.md). Cada etapa acrescenta aqui os
arquivos que passa a ler. Versão do formato: `beuversion = 1`.

Estado: etapas 0 e 1. O `pack.def` é lido e validado e a profundidade (eixo Z) já funciona dentro do motor. `level.def`, inimigos,
itens e HUD ainda não são interpretados: o validador só confere se os arquivos citados existem.

**Nada disso foi visto rodando.** Os testes de host cobrem as regras e os ganchos com dados simulados. Ainda não há botão que
ligue o modo (`Beu_SetActive`): isso entra com o fluxo de menus (etapa 5). Não foi testado em celular nem com a luta completa.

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

Sai com código 1 se houver erro. O jogo ainda não lê pacotes: isso entra na etapa 5 (fluxo e menus), com a leitura de arquivos
pelo motor no lugar do `stdio` do validador.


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
o `common1.cns`. Números 6900 a 6999 são reservados. Hoje há o estado **6900** (andar em 8 direções, usando
`holdfwd/holdback/holdup/holddown` do `.cmd`). O personagem entra nele a partir do estado -1; o trecho está no comentário do arquivo.
Sem `walk.up/down` o personagem anda em profundidade a 60% da velocidade para frente.

Um personagem MUGEN comum **não** anda em profundidade sozinho: o `.cmd` dele usa cima para pular e baixo para agachar.
Precisa do trecho acima no estado -1.

### Limites desta etapa

- A profundidade do corpo é a mesma para todos (`bodydepth` do cenário). Não há `[Size]` de profundidade por personagem.
- A profundidade do ataque é por personagem, não por HitDef.
- Explods e helpers: o helper herda a lógica normal (z próprio); Explod não é deslocado pela profundidade.
- A câmera ainda não segue z nem trava por seção (etapa 2). Cenários 3D não usam a faixa.
- Ainda não há empurrão entre personagens do mesmo time (inimigos se sobrepõem até a IA da etapa 3 tratar disso).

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
| `data/MugenA/beu_common.cns` | Estados comuns do modo. |
| `src/select.h` | `GAME_MODE_BEATEMUP = 9`. Ainda sem título na tela de seleção (a tabela `mode_titles` não o cobre). |

Testes: `tests/beu/test_beu.c` (`beu_tests`), `tests/beu/test_depth.c` (`depth_tests`), `tests/simul/test_beu_engine.c` (código real de `beu_engine.c` sobre `Player` em memória) e `tests/simul/test_cns.c` (o parser real de estados lendo `beu_common.cns`).
