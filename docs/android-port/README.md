# Port Android do mugen-unleashed — índice e protocolo de handoff

> **Leia este arquivo primeiro.** Ele é o ponto de entrada para qualquer conversa ou conta nova.

## Objetivo
Portar o `mugen-unleashed` (reconstrução em C do M.U.G.E.N 1.1 Beta 1, repo `Thalyson42/MugenA`,
hoje só Win32 x86/MSVC) para **Android**, com renderers **Vulkan** e **OpenGL ES (GLES)**.
Depois do port, haverá uma segunda etapa de **alterações/novos recursos** (fase reservada, ver `02-fases.md`).

## Decisões fixas
- **ABI:** `arm64-v8a` nativo, sem emulação (D-001). **Dispositivo de referência:** Samsung **SM-A065M** (relatório em D-010).
- **Renderers:** software (primeiro) → GLES → Vulkan; os três ficam no projeto (D-010).

## Princípios (valem para todas as conversas)
1. **Uma conversa = uma fase.** Cada fase tem tarefas, arquivos de entrada e critério de pronto em `02-fases.md`.
2. **O build do Windows não pode quebrar.** O build x86/MSVC é a referência de comportamento. Mudanças de
   plataforma ficam atrás de `MUGEN_PLATFORM_ANDROID` / `__ANDROID__` ou na camada `src/platform/`.
3. **Comportamento fiel ao original.** O repo reproduz bugs do original de propósito (ver `docs/ANALYSIS.md`).
   Correções e recursos novos devem ser marcados no código (`/* MUGEN-UNLEASHED: ... */`) e só entram na fase de alterações.
4. **Nada de dados do jogo no repo.** O usuário traz o próprio M.U.G.E.N 1.1b1.
5. **Toda decisão técnica vai para `03-decisoes.md`.** Toda conversa termina atualizando o **Quadro de status** abaixo.

## Quadro de status  (atualizar ao fim de TODA conversa)
| Fase | Nome | Estado | Branch / commit | Última conta/conversa | Observações |
|---|---|---|---|---|---|
| P0 | Fundação e decisões | EM ANDAMENTO | — | — | docs criados; D-001 e D-010 decididas (arm64 nativo; SM-A065M; software→GLES→Vulkan); D-002..D-006 pendentes |
| P1 | Build Android (NDK/CMake/Gradle/CI) | CONCLUÍDA | `android/p1-build` @ 6b561ce (PR → `android/main`) | conversa P1 #1 + coordenadora | CI Android e Build Windows verdes no PR; APK rodou no aparelho (relatório em D-010). Pendente menor: o botão "Copy report" não aparece no app (ver LOG) |
| P2 | Portabilidade do código (64 bits, Win32, `__stdcall`) | CONCLUÍDA | `android/p2-portabilidade` (run #9 do `android.yml` verde; `Build` Windows verde no lote 2) | conversa P2 #1 | `src/*.c` compila para arm64 pelo NDK (`mugen_core`, CI conta os `.o`); D-012 e D-013. Windows só foi verificado por compilação, não por execução |
| P3a | Plataforma sem SDL (tempo, arquivos, log, erro) | CONCLUÍDA (auto-teste 19/19 no A065M; mesclada na `android/main`, PR #4) | `android/p3-plataforma` | conversa P3 #1 | Resolve D-002 (A, condicional) e D-005 (C); testes de host em `tests/platform`; D-014 |
| P3b | SDL + ciclo de vida + boot (janela/superfície) | EM ANDAMENTO (M1–M3 CONCLUÍDOS e verificados no A065M; resta fechar o P3b: PR para `android/main`; pendências abertas: traços escuros no menu, tela preta de alguns segundos ao voltar após muito tempo em segundo plano) | `android/p3b-sdl` | conversa P3b #1 + coordenadora | M1a: SDL2 2.32.10 + sdl12-compat vendorizados, SDLActivity, `SDL_main` de teste (D-015); CI Android e Windows verdes no commit 567cf4a; janela, renderer GLES2 e ciclo de vida confirmados no A065M. M1b (API SDL 1.2 `SDL_SetVideoMode` 16 bpp): sonda pronta, lógica validada no host (D-015 5b: `libmugen.so` liga só `libSDL.so`); D-016: assinatura de debug fixa. Faltam M1c, M2 (D-003 + ligar `mugen_core`), M3 (ciclo de vida no engine), M4 (verificação em execução, orientação) **M3 (ciclo de vida) verificado:** Home→voltar (5 s) retoma de onde parou; ANR do SDL2 corrigido (D-018). Diagnósticos temporários listados em `05-diagnosticos-a-remover.md` (remover no P12). |
| P4 | Áudio e BGM | **CONCLUÍDO** (confirmado no A065M em 2026-11-30: SFX, BGM MP3 com loop, música de demo/stage, .ogg, Home e bloqueio de tela param e retomam sem problema; logs sem underrun nem erro; MIDI/MOD não suportados, D-037) | `android/p3b-sdl` | conversa P4d #1 | D-019, D-023, D-035, D-036, D-037; `tools/vendor-p4d.sh` já rodado |
| P5 | Primeiro boot (renderer software → tela de título) | **DESEMPENHO CONCLUÍDO** (fatia de desempenho; lutas jogáveis a 60 fps no A065M na maioria das cenas, 54,5 fps mediana na cena de aditivo mais pesada medida: Dio; D-025 a D-047; ver LOG 2026-12-02; falta o resto do P5 original: escala/letterbox e `mugen.log` diferencial contra o Windows) | `android/p3b-sdl` | — | **Marco M1** |
| P6 | Abstração de renderer | **CONCLUÍDA** (`Build` Windows verde; APK no A065M: luta a ~61 fps, sem crash, igual ao P5; GL do Windows só verificado por compilação) | `android/p6-renderer` @ d00759c (PR → `android/main`) | conversa P6 #1 | D-050; `render-api.md`; o GLES é o P7 |
| P7 | Backend GLES | **CONCLUÍDA, opt-in** (D-052/D-053: `RenderMode = GLES` roda no A065M: menu, seleção, luta, volta do fundo e rotação, ~61 fps, sem erro; paridade fina de cores/efeitos e 24/32 bits só pelo uso do dono; o padrão continua `System`) | `android/p7-gles` | conversa P6 #1 | **Marco M2** |
| P8 | Backend Vulkan | **CONCLUÍDA** (V8.1 a V8.5 verificados no A065M: Vulkan completo com `RenderMode = Vulkan`, fallback para o GLES testado, 0 erros de validação; D-054 a D-058; falta só o PR para `android/main`) | `android/p8-vulkan` | conversa P8 #1 | **Marco M3** |
| P9 | Modelos 3D / shaders de ambiente | **PULADA** (D-060; plano em D-059 para retomar; modelos não desenham no Android, sem crash) | `android/p9-modelos3d` | conversa P9 | |
| P10 | Entrada e controles de toque | **CONCLUÍDO** (confirmado no A065M em 2026-11-30: toque, layout, gamepad Bluetooth com hot-plug e toque juntos; D-040) | `android/p3b-sdl` | — | toque, gamepad, teclado, tela de controles |
| P11 | App shell, dados do jogo, ciclo de vida | **CONCLUÍDA** (M11.1 a M11.4 verificados no A065M: tela Vídeo D-061, ciclo de vida D-062, cfg D-063, instalação limpa; escala fora do escopo; falta o PR) | `android/p11-shell` | conversa P9/P11 | |
| P12 | QA, desempenho e release | **EM ANDAMENTO** (M12.1: release sem diagnósticos + APK de diagnóstico manual, D-064, verificado no A065M; M12.2 release assinado escrito (D-065), falta a chave do dono e rodar o workflow) | `android/p12-release` | — | **Marco M4** |
| P13 | Alterações pós-port: Showcase | **EM ANDAMENTO** (S1 escrita, não testada no aparelho; S2 a S6 por fazer) | `android/p13-showcase` | conversa P13 #1 | projeto em `07-showcase.md`; D-068 |

Estados: `não iniciada` · `EM ANDAMENTO` · `BLOQUEADA (motivo)` · `CONCLUÍDA` · `reservada`.

## Arquivos desta pasta
| Arquivo | Para quê |
|---|---|
| `README.md` | este índice, protocolo e quadro de status |
| `01-analise-do-repo.md` | o que foi descoberto no código e os riscos do port |
| `02-fases.md` | cada fase: objetivo, tarefas, **arquivos a levar para a conversa**, critério de pronto |
| `03-decisoes.md` | registro de decisões (ADR) e perguntas em aberto |
| `05-diagnosticos-a-remover.md` | **lista dos diagnósticos temporários** (watchdogs, spritediag, passos de CI…) a remover antes do release, com tag `REMOVER-NO-RELEASE` no código |
| `07-showcase.md` | projeto do modo Showcase (P13) |
| `06-melhorias-futuras.md` | **melhorias opcionais para depois do projeto finalizado** (foco de áudio em ligação, MIDI/MOD…) |
| `04-modelos-de-conversa.md` | prompt de abertura, bloco de handoff de fechamento, checklist de troca de conta |
| `LOG.md` | (criar na P1) diário curto: uma entrada por conversa |

## Como abrir uma conversa nova
1. Abra a fase no quadro; confirme que as fases de que ela depende estão `CONCLUÍDA` (grafo em `02-fases.md`).
2. Cole o **prompt de abertura** de `04-modelos-de-conversa.md`, trocando `<FASE>`.
3. Anexe/cole **somente** os arquivos listados na fase em "Arquivos para levar" + `README.md` + `03-decisoes.md`
   + a última entrada do `LOG.md`. Não leve o repo inteiro.
4. Se a conversa tiver acesso ao repo (clone), diga a branch e o último commit.

## Como fechar uma conversa
Peça o **bloco de handoff** (`04-modelos-de-conversa.md`), commit as mudanças na branch da fase, cole o bloco
no `LOG.md` e atualize o quadro acima.

## Troca de conta (checklist curto)
Ver `04-modelos-de-conversa.md`, seção "Troca de conta". Resumo: tudo que a outra conta precisa está **no repo**
(esta pasta + `LOG.md` + branches). Nada depende do histórico de chat.
