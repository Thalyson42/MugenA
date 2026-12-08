# P13 · Showcase (modo demonstração de personagens) — projeto

> Documento de projeto do P13 (decisões do dono em D-068).
> Escrito a partir da leitura do código do repo (clone raso) e do kfm720 enviado. **Nada foi compilado nem executado.**
> Números de linha são do clone de 2026-12-07 e podem mudar.

## 1. A ideia em uma frase

Um modo novo, ao lado do Training: escolhe 2 personagens + stage, entra na luta, **ninguém é controlado por jogador nem por IA**.
Um **Diretor** faz o personagem executar golpes sob demanda (o jogador toca num golpe da lista e assiste), com tudo reagindo
normalmente no outro lado: acerta, agarra, projétil, helpers.

## 2. O que a engine já tem (verificado no código)

| Achado | Onde | Por que importa |
|---|---|---|
| Modo Training = `team_variant == 3`: tempo infinito, sem KO, recuperação de KO, vida/poder recarregam | `matchload.c:1488`, `round.c:734`, `playerstate.c:688` | Quase todo o "palco" do showcase já existe. O showcase liga `team_variant = 3` + uma flag própria e herda isso de graça |
| Script de seleção do Training (P1, P2, stage) | `select.c:1718` `Charsel_SetupMode` | Copiar o `case` para um modo novo |
| Cada personagem tem buffer de entrada próprio (`InputBuf`) e histórico de comandos (`CmdState`) | `playerinput.c`, `cmdinput.c`, `char.c:233-243` | É por aqui que "apertar botões" vira golpe. O Diretor escreve neste buffer, como faz a IA |
| `InputBuf.locked` ignora entrada | `playerinput.c:56`, `round.c:~806` | Dá para silenciar o toque/teclado nos dois personagens e injetar só o que o Diretor quiser |
| Comandos já compilados: `CmdEntry.steps` (teclas, tempo, carga), `CmdSet.names` | `char.h:50-74` | Dá para **gerar a sequência de teclas** de qualquer comando a partir do `.cmd`, sem escrever nada à mão |
| `p->cmd_active[label]` é o que `command = "x"` lê | `trigger.c:1734` | Atalho: ativar o rótulo direto (o "resultado" do comando) |
| CNS já vem compilado: `StateDef.ctrls` → `StateCtrl` (tipo `CHANGESTATE`, triggers por grupo, `triggerall` = grupo -1) com o rótulo do `command` em `Trigger.value` | `player.h:547`, `expr.h:103`, `trigger.c:934` | Dá para **listar os golpes automaticamente** lendo os estados, sem reparsear texto |
| Reset de round: `Round_Reset` manda todos para o estado 5900 (que leva à intro) | `matchload.c:~1462` | "Rever intro" e "voltar tudo ao início entre golpes" |
| Paleta SFF v1: `PalRemap_Set` com `pal_no` | `char.c:2576` | Trocar cor em luta é viável; senão reinicia a luta com a cor nova |
| Teclas do menu de Training passam por `Match_Update` | `gameflow.c:420` | Ponto para o menu do showcase receber as teclas do overlay de toque |
| Menu do Training é desenhado pelo motor com fontes embutidas | `title.c:1794+`, `gameloop.c:1054` | O menu do showcase pode ser feito igual: **zero mudança em Kotlin** |

## 3. Por que "botão → ChangeState N" não basta

No `kfm720.cmd`:

- **Agarrão base** (`State -1, Kung Fu Throw`): só acontece com `command = "y"` **+** `holdfwd` ou `holdback` **+** `p2bodydist X < 12` (ou 20) **+** inimigo em pé/agachado e não apanhando.
- **Golpes aéreos**: exigem `statetype = A`. Alguns só saem em cadeia (`stateno = 600`, `movecontact`).
- **Kung Fu Zankou**: exige `var(1)` (condição de combo) e, o super, `power >= 330`.
- **Cancelamentos**: `stateno = 200` e `time > 6`.

Ou seja, cada golpe tem um **contexto** (estado, distância, poder, golpe anterior). Entrar direto no estado N pularia a checagem de poder, de acerto e
de efeitos colaterais, e quebraria agarrões, helpers e sequências dentro de agarrão. O Diretor precisa **preparar o contexto, disparar e verificar**.

## 4. Arquitetura

### 4.1 Modo e fluxo
- `GAME_MODE_SHOWCASE` (novo, em `select.h`) + item "Showcase" no menu do título (`motif.c:25`, `title.c`).
- Seleção: mesmo script do Training. Cores escolhidas na seleção como sempre.
- Ao carregar a luta: `team_variant = 3` e `g_showcase.on = 1`. O menu de Training **não** abre (`gameloop.c:85`).
- Estado novo fica em `struct Showcase g_showcase` (arquivo próprio). **Não mexer no layout de `GameVars`/`Player`** (têm `MUGEN_ASSERT_OFFSET`).
- Todo trecho novo marcado `/* MUGEN-UNLEASHED: showcase */` e inerte fora do modo. O build do Windows continua igual.

### 4.2 Diretor (`showcase.c`)
Roda **todo tick, antes do loop do `Ai_Tick`** em `round.c:861`, assim o que ele injeta passa pelo caminho normal (`Player_UpdateInput`).

- Os dois jogadores ficam com `ai = 0` (não usar `ai = 1`: helpers copiam o histórico do root quando `root->ai != 0`, `char.c:~228`) e `input.locked = 1`.
- O Diretor escreve no buffer com função própria (solta o `locked` só para escrever).
- O **ator** é um dos dois (alternável no menu). O outro é o **alvo**: parado, sem entrada, reagindo como qualquer personagem.

### 4.3 Catálogo de golpes (`MoveBook`), 3 fontes somadas
1. **Varredura automática** ao carregar (barata, uma vez). Para cada `StateCtrl` `CHANGESTATE` do estado -1 com `command = "…"`:
   - rótulos e nomes de comando (`CmdSet.names`), estado de destino (`value`, quando constante);
   - **requisitos lidos dos triggers**: `statetype` S/C/A, `p2bodydist`, `power >= N`, `stateno = X` (pré-requisito/cadeia), `ctrl`, `hold*`;
   - `var()`, `Random` e coisas que a varredura não resolve: o golpe fica marcado "precisa de receita".
   - **Sequências dentro de agarrão/rekka**: controladores `command` em estados ≠ -1 viram arestas "estado X → (comando c) → estado Y".
   - Categorias automáticas: Normais (em pé/agachado/ar), Especiais, Supers (custo de poder), Agarrões (distância + `hold`), Movimento, Provocação.
2. **Receitas** (arquivo de texto opcional, fora da pasta do personagem: `data/showcase/<personagem>.txt`): nome, categoria, preparo, passos. Corrige e complementa a varredura.
3. **Gravador** (fase tardia): grava as teclas que você apertou + o contexto inicial e salva como receita. **Como você está no celular sem PC, esta é a ferramenta que resolve os golpes que a varredura não entende.**

### 4.4 Executor: Preparar → Disparar → Verificar → Encerrar
- **Preparar**: leva o ator ao contexto: estado (S/C/A via `Ml_ChangeState` ou pulo real), distância ao alvo (posição), poder cheio, `ctrl = 1`, e o **golpe anterior** quando há `stateno = X` (executa a receita dele, espera a janela de `time`/`movecontact`). Alvo em pé, parado.
- **Disparar**, do mais fiel ao mais direto:
  1. **Teclas sintetizadas** a partir de `CmdEntry.steps` (QCF, carga, toques repetidos, `>`, `/`) com `PlayerInput_Push`: o reconhecimento é idêntico ao de um jogador. Direções "segurar" (`holdfwd`) são teclas realmente seguradas.
  2. **Rótulo direto**: `cmd_active[label] = buffer.time` (o atalho que você descreveu).
  3. **Último recurso**: `ChangeState` direto, marcado como "forçado" no menu.
- **Verificar**: em até ~20 ticks, `stateno` do ator virou o esperado (ou saiu de idle). Se não, tenta o próximo método. Se nenhum funcionar, o golpe fica cinza na lista e vai para o `mugen.log` (vira pauta de receita).
- **Encerrar**: espera o ator voltar a idle **e os helpers dele terminarem** (ou tempo máximo), recarrega vida/poder, reposiciona os dois. Depois disso a lista fica livre para o próximo toque.

### 4.5 Casos que você citou
| Caso | Como fica |
|---|---|
| Agarrão base | Preparo coloca na distância e segura `F`/`B`; dispara botão. Receita da varredura sai de `p2bodydist` e `hold*` |
| Command grab | Mesmo fluxo, comando do `.cmd` |
| Sequência dentro do agarrão | Aresta "estado → comando → estado" do catálogo: o Executor dispara o agarrão e depois os comandos seguintes na janela certa |
| Projétil | Nada especial: o `Projectile` do personagem sai e acerta o alvo normalmente |
| Invocação (helpers com moveset próprio) | Helpers rodam a própria máquina de estados sem o Diretor. Só o Encerrar espera eles sumirem |
| Golpes no ar | Preparo faz o pulo real, dispara no ponto certo do pulo |
| Supers | Preparo enche o poder |
| Intros diferentes | Menu "Cenas": **Rever intro** (`Round_Reset`) e entradas para estados de cena encontrados no CNS (intro, provocação 195, poses de vitória 180/181 no kfm720) |
| Cores | Menu "Cores 1–12": troca em luta se der (SFF v1, `char.c:2576`), senão reinicia com a cor |

### 4.6 Menu e controles (sem mexer em Kotlin)
- Painel semitransparente sobre a luta, **o jogo não pausa**. Desenhado pelo motor, navegado pelas teclas que o overlay de toque já envia (cima/baixo, A confirma, B volta, Start esconde).
- Esquerda: categorias. Direita: golpes do ator, com o comando ao lado (ex.: `QCF + x`). Cinza = não funcionou.
- Topo: legenda do golpe em execução.
- **Demo automática**: toca a lista inteira em ordem, com legenda, reiniciando entre golpes; qualquer toque pula.

## 5. Pontos de integração

| Arquivo | Mudança |
|---|---|
| `select.h` / `select.c:1718` | novo modo + `case` copiado do Training |
| `motif.c:25`, `title.c` | item "Showcase" no título |
| `gameloop.c:85` | não abrir menu de Training no showcase |
| `round.c:~806` e `:861` | silenciar entrada; chamar `Showcase_Tick()` antes do `Ai_Tick` |
| `gameflow.c:420` | `Showcase_HandleKey()` ao lado de `Training_HandleKey` |
| `gameloop.c:1054` | `Showcase_Draw()` no pré-present |
| novo `src/showcase*.c/.h` | Diretor, varredura, executor, menu, receitas |
| `CMakeLists.txt` | adicionar os arquivos (Windows e Android) |

## 6. Fases (uma por conversa, como no resto do projeto)

| Fase | Entrega | Pronto quando |
|---|---|---|
| S1 | Modo + item no título + seleção + luta com os 2 parados e entrada silenciada + menu vazio abrindo/fechando | no A065M: título → seleção → luta, ninguém se mexe com o toque, Start abre/fecha painel |
| S2 | Varredura do CNS (só lista) + teclas sintetizadas para normais e especiais de chão | kfm720: lista completa e agrupada; tocar num normal e num especial executa |
| S3 | Preparar/Verificar/Encerrar: ar, agarrões (base e command), supers, cadeias, helpers | kfm720 completo + um personagem com agarrão de comando + um com helpers; falhas vão para o log |
| S4 | Cenas (intro, vitória, provocação), cores, demo automática com legenda | demo roda um personagem inteiro sem intervenção |
| S5 | Receitas em arquivo + gravador | grava um golpe que a varredura não entende e reproduz |
| S6 | Acabamento: alternar ator, opções do alvo (em pé/agachado/defendendo), desempenho | 60 fps mantidos no A065M durante a demo |

## 7. Riscos e limites

- **Varredura estática não resolve tudo** (`var()`, `Random`, triggers criativos). Por isso existem receita e gravador; a expectativa realista é a varredura acertar a maioria dos golpes de personagens "padrão" e falhar em personagens muito customizados.
- **Estados de agarrão do dono em vítima** (`custom_states` / `custom_cmds`, `player.h:241-247`): sequências onde quem aperta é a vítima são raras, mas existem; começar sem suporte.
- **Determinismo**: golpes com `Random` podem variar de uma execução para outra (aceitável em showcase).
- **Fidelidade ao original**: tudo atrás da flag do showcase; `GameVars`/`Player` intactos.
- **Dados de teste**: o repo não guarda dados de jogo. Testes de host da varredura usam CNS/CMD sintéticos; os reais rodam no aparelho com o kfm720.
- **Não verificado**: nada foi compilado ou rodado; não li `round.c`, `gameloop.c` e `title.c` por inteiro; não confirmei no `common1.cns` do seu `data/` o caminho 5900 → intro; `TITLE_ITEM_COUNT` pode ter dependências em arrays fixos.

## 8. Decisões do dono

1. Menu do showcase: **desenhado pelo motor** (sem Kotlin) ou botões novos no overlay (mais trabalho, ver melhorias futuras #3/#4)?
2. Disparo padrão: **teclas sintetizadas** (fiel) ou rótulo direto (mais simples, menos fiel)?
3. Entre golpes: **reiniciar posições e recarregar** ou deixar o alvo onde caiu?
4. O alvo reage (**sim**) ou é um boneco imortal parado?
5. Entrada no menu do título: **item novo "Showcase"** ou atalho só no launcher Android?

**Respondido (2026-12-07):** item no menu do título (5) e o alvo reage aos golpes (4). Itens 1 a 3 ficam com os padrões em negrito.
