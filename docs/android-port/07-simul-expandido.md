# P16 — Modo Simul expandido (até 4 por equipe, 8 lutadores)

Branch: `android/p16-simul-expandido` (a partir de `android/main` @ 41511eb). **Não mesclar na `android/main` sem autorização do dono.**
Decisões: D-081 a D-086 em `03-decisoes.md`. Este arquivo é a auditoria e o registro de etapas/testes.

## 0. O que a referência (Cyber's Workshop) realmente documenta

As duas páginas (`engine-patches-for-mugen-1xx`, `mugen-engine-patch-differences`) descrevem só o essencial do patch "1.1b EX+":

| Documentado | Onde está implementado aqui |
|---|---|
| Tamanho de equipe ajustável, até 4 por lado (4v2, 3v4…) | etapa 3 (menu Simul) |
| Retratos/nomes na tela Versus (até 4 nomes, conforme a versão) | etapa 6 |
| Em Simul que não é 2v2, os demais personagens têm o X perto do parceiro mais próximo (não aleatório) | etapa 4 |
| IA de Simul refeita: o humano controla 1, os demais são IA | etapa 5 |
| Correções de bugs/otimização, 4 GB (irrelevante em ARM64) | n/a |

**Não documentado pelas páginas** (portanto decisão de projeto do MugenA, não "reprodução do patch"): chaves P5–P8 em
`fight.def`/`system.def`, câmera para 8 lutadores, semântica de `Partner`/`EnemyNear` com mais de 2 jogadores por lado,
limite de helpers, regras de KO/vitória para equipes de tamanhos diferentes. Tudo isso está marcado nos commits e em D-081..D-086.
Nenhum executável do patch foi analisado; o patch binário não é usado.

## 1. Auditoria (estado de `android/main`)

### 1.1 Já suporta 4 por equipe (nada a mudar)
- `TeamMember.slots[4]`, `TeamSel.members[4]`, `TeamSel.member_data[4][4]` (persistência por membro × slot), `CursorMember members[4]`,
  `CharselCursor`, `Mt*`/versus `cells[2][4]`.
- Número do jogador: `TeamSlot.player = side + 1 + 2*slot` → P1,P3,P5,P7 (lado 0) e P2,P4,P6,P8 (lado 1). **Coincide com a organização pedida.**
- `team_side = (team != 0) + 1` (1/2) e o líder (`players[team_side]`, dono da barra de poder) continuam sendo P1/P2.
- `Player_GetEnemy`, `Player_CountEnemies`, `Player_GetPartner`, `Player_CountPartners`, `Player_FindEnemy`, `Player_FindById`,
  `Player_Unlink`, `Player_InEnemyGuardDist`, `Players_CheckHits` e o laço de `Round_*` percorrem `players_first..players_last`
  (ou `1..player_slots`) e já são genéricos (`Enemy(n)`, `Partner(n)`, `NumEnemy`, `NumPartner`, `PlayerID`, `PlayerIDExist`, `TeamSide`).
- `hit_pending[]`/`hit_ids[]` são alocados com `player_slots + 1` ints; canais de som `player_slots*canal + index + 1000`.
- Cache de personagens (`PlayerCache_Load/Release`): personagem com `cache_count > 0` nunca é expulso; se não há como expulsar o cache
  cresce. Dois slots com o mesmo personagem compartilham `CharData` (cache_count++), sem duplicar sprites; paletas distintas por `PalReserve_*`.

### 1.2 Presume 2 jogadores por equipe / 4 jogadores principais (a mudar)
| Item | Arquivo | Estado |
|---|---|---|
| Helpers começam no índice 5; `player_slots = helper_max + 4` | `helper.c`, `matchload.c:Helpers_Alloc`, `system.c:1314` | **conflito com P5–P8** → etapa 1 |
| `Helpers_Alloc`: corte em `idx > 63`; `player_chars[64]` e `players[65]` | `matchload.c`, `game.h` | índice máx. 8+56=64 cabe em `players[65]`/`hit_players[65]`/`pal_groups`; `player_chars[64]` seria estourado em `Players_Free` → etapa 1 |
| `Player_GetNearEnemy`: só 2 inimigos fixos (`players[2],[4]`) | `playerrel.c` | etapa 2 |
| Contexto de trigger: `e1,e2,p3,p4` por `index+2` com `idx>4`; `Partner`/`P4` | `trigger.c:1524..1585` | etapa 2 |
| `StateRunCtx.partner` por tabela 1↔3, 2↔4 | `statedef.c` | etapa 2 |
| KO de parceiro: `playerpush=0`, `screenbound=0` só para 1..4 | `playerstate.c:635` | etapa 2 |
| Menu Simul: um item com `min=max=2`; `target->count = 2` | `select.c:TeamMenu_Init`, `:935` | etapa 3 |
| `step->count == 2` em `Charsel_StartChars` e `swap` (simul_mode) | `select.c:965,2517` | etapa 3 |
| `TeamSel_Fill` com `AUTO_TEAM`, `Charsel_SetStep(..., 2)` (Arcade/Versus/Watch/Survival) | `select.c:1659..1707` | etapa 3 |
| Posições iniciais: `Round_PlacePlayers` só P1..P4 (`startx[4]`, `facing[3]`) | `matchload.c:1641` | etapa 4 |
| `override_ai/life/power[4]`, `cmdline.player[4]`, `load_ticks[5]` | `game.h`, `matchload.c` | ficam em P1..P4 (linha de comando); `load_ticks` já protegido por `n-1<4` |
| `pos z` (pré-1.0) usa `startz[min(index-1,4)]` | `trigger.c:1700` | mantido (P5+ → `p1facing`, igual a hoje) |
| Barras: `simul_lifebar[4]`, `simul_face`, `simul_name` (4 jogadores) e `Mt_SideBars` por `players[3+side]` | `fight.h`, `match.c`, `system.c` | etapa 6 |
| Telas: continue/result/versus/win usam `players[1..4]` | `continue.c`, `result.c`, `versus.c` | etapa 6 |
| Fila de pré-cache: 4 entradas (cabe: só pré-carrega o próximo membro) | `playerstate.c` | sem mudança |
| `Match_CheckOver`/KO: loop por `match_members[t].count` | `round.c:125..165` | já genérico; regra "parceiro IA não conta" revisada na etapa 7 |
| Câmera: loops `players_first..last` | `camera.c` | genérico; margem/zoom revisados na etapa 4 |

### 1.3 Falsos positivos descartados
Os `for (i = 1; i <= 4; i++)` de `ai.c` são teclas de direção, não jogadores; `i < 4` de `char.c:2226`/`system.c` são persist
vars e `[Simul Lifebar]`.

## 2. Etapas
1. **Slots/helpers**: constantes `MUGEN_TEAM_MAX_SLOTS`, `MUGEN_MAIN_PLAYERS (8)`, `MUGEN_FIRST_HELPER (9)`; helpers de 9 a `helper_max+8`.
2. **Relações**: `EnemyNear` com N inimigos, `Partner` com N parceiros (anel), contexto de trigger e `StateRunCtx`.
3. **Menu e seleção**: Simul 2–4 por lado, independente por lado, assimétrico.
4. **Posicionamento e câmera**.
5. **IA/controle** (humano = 1º slot; demais IA; modos cooperativos).
6. **HUD, Versus, vitória** (8 barras, fallback).
7. **Regras de combate**, memória e encerramento.
8. **Testes** (host, CI) e checklist do aparelho.

## 3. Registro de testes

### Automatizados (rodados; CI verde no commit c70d105, run 48393708824)
| Teste | Onde | Resultado |
|---|---|---|
| Compilação Android arm64-v8a (NDK r27, `assembleRelease`) + checagens do APK | CI | passou |
| Sintaxe de todos os `src/*.c` (host x86-64, flags Android); só `model.c` não roda (header gerado) | aqui | passou |
| `tests/simul` (1498 verificações): constantes e limite de helpers (56 slots, último = índice 64); números P1..P8 por lado; `EnemyNear` idêntico ao original para 2 inimigos e permutação válida para 1..4 (com empates); anel de parceiros para todos os tamanhos 1..4 nos dois lados; posições iniciais (stage padrão, limites apertados, sem limites, P3 sobre P1); regra de KO do parceiro IA; **as 16 combinações 1v1..4v4 (inclui 1v4, 2v4, 3v4 e os lados invertidos)**: sem identificador repetido, lados separados, parceiros e inimigos corretos | CI + aqui | passou |
| Limites de arrays: `players[65]`/`hit_players[65]`/máscaras de paleta cobrem o índice 64; `player_chars[64]` protegido; leitura além de `CursorMember[4]` corrigida | revisão + `tests/simul` (constantes) | revisado, sem teste de execução do motor |

### Ainda NÃO testado (precisa do aparelho SM-A065M ou de um host que rode o motor)
O motor não roda neste ambiente (sem NDK/dispositivo), então o comportamento de partida real **não** foi exercitado:
- Menu Simul (valor 2..4 por lado), todas as combinações em Versus/Arcade/Survival/Watch/Co-op; 1v1, 2v2, Turns e Single como regressão.
- IA: o humano controla só o 1º, cada IA decide sozinha; co-op; Watch.
- Triggers com personagem de teste: `Enemy`, `EnemyNear(n)`, `Partner`, `NumEnemy`, `NumPartner`, `PlayerID`, `PlayerIDExist`, `TeamSide`, `TeamMode`, `P2Dist`, `P2BodyDist`, `Target`, `Helper`, `P3Name`/`P4Name`, `PalFX`, `HitDef`, `TargetBind` em 3v3/4v4.
- Helpers: criar HelperMax (56) helpers com 8 lutadores; sem conflito de ID.
- Posicionamento e câmera com 8 lutadores (stages estreitos, zoom), sem sobreposição; 1v1/2v2 idênticos.
- HUD: 8 barras/rostos/nomes com screenpack sem `p5..p8` (fallback) e com; tela Versus (4 nomes), vitória/continue/resultado.
- Round: KO, Double KO, Time Over, equipes de tamanhos diferentes (`Team.1VS2Life`), persistência de variáveis, continuidade (Arcade/Survival).
- Memória/desempenho: RAM e quadros/s com 8 personagens (cache não expulsa ativos por construção; nenhum recurso GPU novo é criado, então a destruição adiada do Vulkan não foi tocada), liberação após a partida; rodar as ferramentas de diagnóstico Vulkan já existentes (build diag) numa luta 4v4.


## 4. Segunda auditoria (2026-12-11)
Aplicabilidade dos pontos pedidos (nada foi trocado pelas soluções do Cyber; só o que se mostrou real foi corrigido):

| Ponto | Aplica? | Resultado |
|---|---|---|
| Bug de `Player_FindEnemy` | **Sim**, confirmado | corrigido só em layout estendido (D-087); teste com a função real |
| Limite de 64 entidades / helpers | **Sim, em parte** | colisão de `player_tick[64]` corrigida (D-088); demais arrays ok |
| Co-op 2 humanos + até 2 IAs | **Sim** | era inalcançável; `Team.CoopSize` (D-089) |
| Cenário estreito | **Sim** | largura dos personagens (D-090) |
| Anúncio de vitória 3–4 | **Sim** | nomes unidos em `win2` (D-090) |
| Fallback de 8 lifebars | **Sim** | sem sobreposição/fora da tela (D-090) |
| Retratos no Versus (opcional) | extensão | adiada, documentada |
| Triggers/personagens antigos | revisado | 1v1/2v2 mantêm caminhos originais (`Players_ExtendedLayout`); `EnemyNear` idêntico ao original para 2 inimigos (teste) |
| Arcade/Survival/Watch/Versus assimétricos | revisado por leitura | menus por lado, `char_count` genérico, KO por contagem; execução real só no aparelho |
| Memória/Vulkan | revisado | nenhum código de render/GPU alterado; sem novos recursos GPU por lutador; medir RAM/FPS no aparelho |
| Correções gerais de expressões/State Controllers | **fora do escopo** | avaliar em separado |

Testes novos: `tests/simul/test_engine.c` compila o `src/playerrel.c` real e exercita `Player_FindEnemy` (3 candidatos, 2v2, inativos), `Player_GetNearEnemy` (1..4), `Player_GetNextTeammate`/`HasSimulPartner` (todos os tamanhos 1..4, os dois lados), `Players_DeactivateExtra` e tamanhos dos arrays; `test_simul.c` ganhou larguras e fallback de HUD. Continuam só no aparelho: partida real (IA, câmera, HUD, Versus, round) — as funções grandes (`Round_PlacePlayers`, KO em `round.c`, menus de `select.c`) ainda não rodam em host (dependem de ~100 símbolos).


## 5. Auditoria complementar 3 (2026-12-11, branch `android/p16-simul-auditoria3`, sobre a `android/main` com D-081..D-092)
| # | Ponto | Aplica? | Resultado |
|---|---|---|---|
| 1 | passo 25 padrão x `p3startx` explícito | sim | `g_stageStartExplicit` (D-093) |
| 2 | segundo parceiro à frente do líder | sim | direção "longe do inimigo", atrás do mais recuado (D-093) |
| 3 | espaço para 2 extras em equipe de 3 | sim | divide só entre os presentes (D-093) |
| 4 | fallback só nas lifebars; unidade | sim | barra+retrato+nome juntos, na unidade do motif (D-094) |
| 5 | ocupação / sem espaço | sim | `Simul_HudPlace` (D-094) |
| 6 | testes | — | `test_positions_audit3` e `test_hud_place` (1556 verificações no total) |
Continua só no aparelho: aparência do HUD com screenpacks reais (dimensões de sprites são estimadas), 4v4 em stage com `p3startx` explícito/à frente do líder, 3v3 com limites apertados. Nenhuma alteração no renderer Vulkan.
