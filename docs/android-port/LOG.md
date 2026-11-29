# LOG do port Android

Uma entrada por conversa (modelo em 04-modelos-de-conversa.md). Mais recente no topo.

### 2026-11-28 (noite) · P5 · passo 1 — medir em luta (conversa P5 #1)
Estado: **só instrumentação (nenhuma otimização ainda); CI Android e `Build` Windows ainda não rodaram neste commit; aparelho não testado.** Branch `android/p3b-sdl`. Decisão: **D-025**. Commit com este passo: ver a linha "Commit P5" no fim do bloco.
Achado de leitura (sem aparelho): o APK do CI sai de `./gradlew assembleDebug` (`.github/workflows/android.yml`) e `android/app/build.gradle.kts` não define flags; o AGP passa `CMAKE_BUILD_TYPE=Debug`, então **engine, SDL2, sdl12-compat, Lua e libpng compilam em -O0** (só o `mpg123` tem `-O2` explícito em `cmake/MugenAndroid.cmake`). Isto confirma a hipótese registrada e muda a leitura da linha de base: os ~11,7 ms de `SDL_UpdateRect` (loops de conversão 16→32 bpp dentro do sdl12-compat) e os 15–35 ms de desenho são tempos de código **sem otimização**. Por isso `-O2` entra no plano logo depois da medição (passo 3), medido à parte da mudança de apresentação.
Feito (instrumentação, tudo `REMOVER-NO-RELEASE`, item 8): `mugen_perf.c` ganhou a linha **`perf2:`** a cada 120 quadros apresentados, com o tempo de parede da thread do engine dividido em categorias **exclusivas** (uma categoria aninhada pausa a de fora), em ms **por tick lógico**: `logic` (entrada, `update`, `Game_Tick`, `tick`), `draw-other` (desenho que não cai nas outras: HUD, filas, listas, fontes), `sprites` (`Sprite_DrawSoft`/`Sprite_DrawSoft8`), `rects` (`Gfx_Soft*`: clear, fill/blend de retângulo, linhas, pixels), `bgtile` (`BgElem_DrawParallaxSoft*`), `blit` (`SDL_UpperBlit`/`SDL_FillRect`), `diag` (o próprio gravador do `spritediag`, para ver o custo dele), `update` (`SDL_UpdateRect`/`SDL_Flip`), `wait` (limitador de quadros, `Timer_WaitFrame`: dormir não é trabalho) e `present-other` (resto de `Screen_EndFrame`). Também: `ticks` (iterações do laço), `presented`, `skipped` (= ticks − apresentados: quadros que o engine pulou por atraso) e `timer-resets` (`Timer_ResetFrame`: o engine achou que estava >4 quadros atrasado, ou foco/carga; é câmera lenta), e por tick: nº de sprites, de retângulos, de `UpdateRect`. A linha `perf:` não mudou. Ganchos: `src/platform/perf_hooks.h` (novo), três marcas `PERF_MARK/PERF_TICK` em `src/gameloop.c` (só `#if defined(MUGEN_PLATFORM_ANDROID)`; no Windows viram `((void)0)`), os wrappers do `mugen_spritediag.c` (que já existiam) agora cronometram a chamada real e o próprio registro, e duas entradas novas no `--wrap` (`Timer_WaitFrame`, `Timer_ResetFrame`) no fim do bloco de `--wrap` de `cmake/MugenAndroid.cmake` (**única mexida no CMake; é o arquivo do P4c, só acrescentei 4 linhas no fim do `foreach` de diagnósticos**). Só a thread do engine é contada (TLS). Custo do medidor: 2 leituras de relógio por chamada embrulhada (centenas por quadro; ~0,1–0,3 ms).
Como ler: `wait` alto = sobra tempo (o limitador manda); `wait ≈ 0` e `skipped`/`timer-resets` > 0 = o engine não aguenta 60 Hz. Maior entre `sprites`, `bgtile`, `rects`, `logic` e `update` = onde otimizar. Se `diag` for relevante, ele sai do caminho antes de comparar (é o recorte do item 1, estacionado).
Pendente: o dono grava ~30–60 s de luta (TRAINING e VS MODE contra a CPU, kfm720) com o APK deste commit e manda as linhas `perf:`/`perf2:`; leitura e gargalo vêm no próximo bloco "P5".
Arquivos alterados: src/platform/perf_hooks.h (novo), src/gameloop.c, android/app/src/main/cpp/{mugen_perf.c,mugen_spritediag.c}, cmake/MugenAndroid.cmake (+4 linhas), docs (D-025, item 8 de 05-diagnosticos, este bloco)
Commit P5: o commit de título `android(p5): perf2 - exclusive per-category frame timing for fights (D-025)` (aplicado pelo dono por patch porque a conversa P5 não tem credencial de push; o hash é o do push dele, `git log --oneline -1`). O APK a instalar é o do run do CI desse commit.

### 2026-11-28 (noite) · P10-min · controles de toque mínimos (conversa P10-min #1)
Estado: **código escrito; CI Android e `Build` Windows ainda não rodaram neste commit; aparelho não testado.** Branch `android/p3b-sdl`. Decisão: **D-024**.
Como a entrada chega ao engine (lido no código): `SDLActivity.onNativeKeyDown/Up(androidKeyCode)` → `SDL_SendKeyboardKey` (SDL2) → `SDL_KEYDOWN/UP` → sdl12-compat (SDL 1.2) → `Events_Poll` (`SDL_PollEvent`, `src/events.c`) → `Keyboard_HandleKey` (`g_keyState`, fila de códigos para menus, `g_keyHandler` = `Input_OnKey` → `g_inputState`). O engine **não** lê `SDL_GetKeyState` a cada quadro: só em `Keyboard_SyncState` ao ganhar foco (`System_OnFocusGained`). Tudo é por evento, então injetar teclas no lado Kotlin basta.
Feito: `TouchOverlay.kt` (View por cima da SurfaceView, só Canvas, sem OpenGL; redesenha só quando algo muda): direcional de 8 setores com zona morta, A B C X Y Z, Start (Enter), Esc, e um botão pequeno (anel com ponto, no topo à esquerda, ao lado do ESC) que esconde/mostra tudo (lembrado em SharedPreferences). Multitoque; deslizar entre botões troca de botão; só as **mudanças** viram keydown/keyup (sem repetição). `releaseAll()` em `onPause`, perda de foco, `ACTION_CANCEL`, mudança de tamanho, esconder e desanexar. `MugenActivity` instala o overlay depois do `super.onCreate`. Só P1 (sem troca P1/P2). Nenhum arquivo do engine, de `third_party/` nem do CMake foi tocado; nenhum diagnóstico novo (nada entra em `05-diagnosticos-a-remover.md`).
Teclas (Android → SDL 1.2): setas DPAD → 273/274/276/275; A `,` 44; B `.` 46; C `/` 47; X `l` 108; Y `;` 59; Z `'` 39; Start Enter 13; Esc 27.
**Resultado no A065M (dono, 2026-11-28 noite, APK do run Android 46213822234; CI Android e `Build` Windows verdes em 9c9d6a6): CONFIRMADO.** Sem atraso perceptível, sem tecla presa, multitoque (andar + atacar) funciona, botão de esconder/mostrar funciona. Logcat sem crash/ANR. `perf:` no menu estável: ~31-32 fps, período ~31 ms, CPU da thread do engine ~30 ms, `SDL_UpdateRect` ~10,4 ms, `SDL_Flip` 0 (referência "antes" para o P5).
Adiado para o **P10 completo** (decisão do dono): (1) controles sempre visíveis ao iniciar (hoje o estado escondido persiste em SharedPreferences entre aberturas); (2) tela imersiva (barras do Android ainda aparecem; só então dá para testar os gestos de borda); (3) tamanho/posição dos botões (dono ainda não decidiu se cobrem demais a imagem).
**"Tracinhos escuros do menu" (pendente desde P3b): com os controles funcionando, o item pode ser REINVESTIGADO — não foi investigado e só será quando o dono pedir.**
Arquivos alterados: android/app/src/main/java/io/github/thalyson42/mugen/{TouchOverlay.kt (novo),MugenActivity.kt}, docs (D-024, este bloco)

### 2026-11-28 (noite) · P4b · BGM (MP3) funcionando no aparelho
Estado: **dono confirmou que o MP3 do título toca** (SM-A065M) após D-021 (mutex/cond) e D-022 (overlay `BgmOpenResult`). Logs temporários `bgmdiag:` (item 9) removidos (revert de 38f32fa); a guarda `resampler == NULL` e os fixes ficam.
Pendente do P4b: testar música em outras telas (select/vs/victory) e fundo/foco (BGMBackgroundMode); ogg (vorbisplug.dll não carrega no Android: sem plugin; avaliar libvorbis nativa depois) e MIDI/MOD (sdlmix). Depois: P4c (SDL_ttf/SDL_gfx).

### 2026-11-28 (noite) · P4b · MP3 mudo: causa achada (D-022)
Logcat `bgmdiag:` do dono: arquivo abre, plugin mpg123 abre (`mode=1`), mas o formato vem como `rate=1.55e-312 format=0x2 ch=0`, `resampler=NULL`, `FillBlock got=0`, mixer `paused=1 stopped=1` para sempre. Causa: overlay `(BgmOpenResult*)&s->mode` com `double` desalinhado em LP64 (D-022). Corrigido com struct local. Pendente: dono testa o APK do CI; esperado `plugin open ok ... rate=44100 format=0x8 ch=2`, `resampler setup -> 1`, `FillBlock got>0` e música audível. Logs `bgmdiag:` seguem ligados até a confirmação.

### 2026-11-28 · P4b · crash com MP3 no menu: mutex/cond do pthreads-win32 (D-021)
Estado: **correção feita e checada só por compilação (clang, sintaxe); CI e aparelho ainda não.**
Causa (logcat do dono: SIGSEGV em `Bgm_StreamRead` via `BgmThread_FillBlock`, só com MP3 configurado): `pthread_mutex_init((pthread_mutex_t *)&g_bgmMutex)` e `pthread_cond_init(&start->cond)` assumem handle de ponteiro (pthreads-win32); na bionic o objeto tem 40/48 bytes e sobrescrevia globals vizinhos (`g_bgmStream`, `g_bgmThread`) e o `calloc(16)` do handshake. Sem MP3 ninguém lia o stream, por isso "iniciou sem problema". Detalhes e solução: D-021.
Feito: wrappers `Mugen_Pt*` em `platform_posix.[ch]` (macros só Android), `MUGEN_REAL_PTHREAD` em platform_path.c/platform_app.c, guarda `resampler == NULL` em `Bgm_StreamRead`.
Pendente: dono: `git pull`, instalar o APK do CI, repetir o teste com o MP3 no título e mandar o logcat (`adb logcat -d | grep -i mugen`); esperado: música tocando, sem tombstone. Se ainda cair, o log traz o `BuildId`/pc para simbolizar.
Arquivos alterados: src/platform/platform_posix.[ch], platform_path.c, platform_app.c, src/bgmstream.c, docs (D-021, este bloco)

### 2026-11-28 · P4 · P4b — libmpg123 e BGM (MP3) · conversa P3b/P4 #3
Estado: **P4a CONFIRMADA no aparelho (CI Android e `Build` verdes; o dono ouve os efeitos sonoros no jogo; no logcat `Initializing sound... OK`).** **P4b: código pronto e validado no HOST; CI e aparelho ainda não.** Falta o dono rodar `tools/vendor-p4b.sh`. P4c (SDL_ttf + FreeType + `zoomSurface`) não começada.
Branch: `android/p3b-sdl`. Decisão: **D-020** (complementa D-019).
Feito: `tools/vendor-p4b.sh` + `tools/p4b/mugen-integration.patch` (vendoriza `third_party/mpg123`; alvo `mpg123` SHARED no CMake com gate; `Mugen_LoadLibraryA` mapeia `libmpg123-0.dll` para `libmpg123.so`).
Verificado aqui (host): ver D-020 item 6 (compila, 21 símbolos, MP3 decodificado pela sequência do engine). **Não verificado:** NDK, `dlopen` no app, música no A065M.
Pendente / próximos passos:
1. Dono (Termux, na pasta do repo): `git pull`, `sh tools/vendor-p4b.sh`, `git add .`, `git commit -m "android(p4b): vendor libmpg123 1.33.7 + BGM"`, `git push`. O script também mescla este bloco no LOG e a D-020 em `03-decisoes.md`.
2. Dono: `gh workflow run Build --ref android/p3b-sdl` (Windows) e olhar o CI Android; se falhar, colar o log da etapa que falhou. Conferir no log do CI que `libmpg123.so` entrou no APK (a etapa "Check the SDL stack in the APK" lista as `.so`; se não listar, me avise).
3. Com CI verde: instalar, abrir o menu e mandar `adb logcat -d | grep -i mugen > ~/storage/downloads/mugen-logcat.txt`. Esperado: `Initializing BGM... OK` (antes: `Could not initialize BGM.`) e música no menu/intro se o `data/` tiver MP3 (o 1.1b1 do `kfm`/menu usa `sound/*.mp3`? confirmar nos arquivos do dono; se não houver MP3 no pacote, o dono pode copiar um MP3 e apontar no `system.def`/`select`).
4. P4c: SDL_ttf + FreeType + `zoomSurface` (texto TTF).
Problemas conhecidos / observações:
 (a) **Possível causa do desempenho baixo (HIPÓTESE, não medida):** o APK é `assembleDebug` e o CMake do projeto não define nível de otimização, então o AGP compila tudo (engine, SDL2, sdl12-compat, SDL_mixer) com `-O0`. Isto explicaria o `engine-thread cpu` de 31–46 ms por quadro. Teste barato para o P5: construir com `-O2` (ou variante release) e comparar o `perf:` do `mugen.log`. Não mexi nisso: é decisão do dono/P5 (R2: sem `-ffast-math`, sem FMA, só `-O2`).
 (b) `Initializing pads... failed` no log é esperado (nenhum controle conectado).
 (c) A libmpg123 é compilada com `-O2` mesmo em Debug, por causa da thread de BGM.
Arquivos alterados: tools/vendor-p4b.sh, tools/p4b/*, cmake/MugenAndroid.cmake, src/platform/platform_posix.[ch], third_party/mpg123/** (pelo script), docs/android-port/{README,03-decisoes,LOG}.md (pelo script)
Arquivos que a PRÓXIMA conversa precisa receber: README.md, 03-decisoes.md (D-003, D-006, D-019, D-020), esta entrada, o `mugen.log` + logcat com a música (ou sem ela), `src/bgm.c`, `src/bgmthread.c`, `src/bgmstream.c`.

### 2026-11-27 · P4 · P4a — SDL_mixer 1.2 + libresample reais (SFX) · conversa P3b/P4 #3
Estado: **P4a: código pronto e validado no HOST; CI Android e `Build` Windows ainda não rodaram; aparelho não testado.** Falta o dono rodar `tools/vendor-p4a.sh` (ver abaixo): sem isso o build cai nos stubs de antes (nada quebra). P4b e P4c não começadas.
Branch: `android/p3b-sdl` (sem branch nova). Decisão: **D-019** (opção A confirmada pelo dono).
Feito: `tools/vendor-p4a.sh` + `tools/p4a/*.patch` (vendorizam `third_party/SDL_mixer` e `third_party/libresample` em commits fixos); `android/app/src/main/cpp/mugen_resample.c` (API do libresample do original, multicanal, sobre a upstream mono); `cmake/MugenAndroid.cmake` (alvos `SDL_mixer`, `libresample_up`, `mugen_resample`, gate `MUGEN_AUDIO_REAL`); `mugen_d003_stubs.c` (partes de SDL_mixer e libresample só compilam sem `MUGEN_AUDIO_REAL`).
Verificado aqui (gcc no host, SDL2 2.32.10 + sdl12-compat, áudio `dummy`): ver D-019 item 6 (mixer: abrir, `Mix_QuerySpecEx`, carregar WAV, pan, tocar, hook, QuickLoad_RAW; resampler: mono = estéreo, 22050→44100; os 31 símbolos do engine definidos). **Não verificado:** NDK/bionic, áudio do Android, som no A065M.
Pendente / próximos passos:
1. Dono (Termux, na pasta do repo): `git pull`, `sh tools/vendor-p4a.sh`, depois `git add .`, `git commit -m "android(p4a): vendor SDL_mixer 1.2 + libresample"`, `git push`. O script também mescla este bloco no LOG, a D-019 em `03-decisoes.md` e a linha da P4 no README (se já estiverem lá, não repete).
2. Dono: `gh workflow run Build --ref android/p3b-sdl` (Windows) e olhar o CI Android; se falhar, colar o log da etapa que falhou.
3. Com CI verde: instalar o APK, abrir o jogo (menu/intro) e mandar `adb logcat -d | grep -i mugen > ~/storage/downloads/mugen-logcat.txt`. Esperado: sem a linha `d003 stub: SDL_mixer`, `Opened mixer with parameters (44100, 16, 2, ...)` no `mugen.log`, e som na intro/menu (efeitos; a música ainda não, é a P4b).
4. P4b: libmpg123 (`.so`) + mapeamento do nome da DLL + BGM. P4c: SDL_ttf + FreeType + `zoomSurface`.
Problemas conhecidos / armadilhas: (a) sem a árvore vendorizada o CMake só avisa (`P4a: ... run tools/vendor-p4a.sh`) e usa os stubs; (b) o tamanho do bloco do mixer vem de `[Sound]` do `mugen.cfg` (buffer 2^n); em Android a latência real só se mede no aparelho; (c) SDL_mixer sem decodificador de música: BGM `.mp3` só toca na P4b, `.mid/.mod` ficam sem suporte (o engine registra erro no `mugen.log`, não aborta).
Arquivos alterados: tools/vendor-p4a.sh, tools/p4a/*, android/app/src/main/cpp/{mugen_resample.c (novo),mugen_d003_stubs.c}, cmake/MugenAndroid.cmake, third_party/{SDL_mixer,libresample}/** (pelo script), docs/android-port/{README,03-decisoes,LOG}.md (pelo script)
Arquivos que a PRÓXIMA conversa (P4b) precisa receber: README.md, 03-decisoes.md (D-003, D-006, D-012, D-019), esta entrada, o `mugen.log` + logcat do aparelho com o som da P4a, `src/bgmplugins.c`, `src/bgmthread.c`, `src/bgm.c`, `src/platform/platform_posix.c`.

### 2026-11-26 · P3b · M2 — engine inteiro ligado no libmugen.so (stubs de D-003) · conversa P3b #2
Estado: **M2: CI Android verde no commit 9fc5123 (run 45781733743; o NDK linkou o `libmugen.so` com o `mugen_core` inteiro) e Build Windows verde (run 45781793354). NÃO verificada em execução**: ninguém ainda tocou "Start engine" no A065M. M3 não começada.
Feito: `libmugen.so` = `mugen_core` (81 arquivos de `src/`) + `mugen_platform` + JNI + `mugen_sdl_probe.c` (agora `Mugen_SdlProbeMain`) + `mugen_d003_stubs.c` (SDL_mixer, SDL_ttf, `zoomSurface`, libresample; D-003) + `mugen_gl_stubs.c` (GL 1.1 e GLEW; D-013); `mugen_p3a` e `mugen_p3a_support.c` removidos; o `SDL_main` exportado é o do engine (`src/sdlmain.c`), que roda a sonda M1b quando o app pede (`Mugen_SetStartMode`, JNI `Native.setStartMode`); app: botão **"Start engine (P3b M2)"**, e o relatório mostra o fim de `mugen.log` ao voltar; `MugenActivity` registra-se em `Native.activity` para o diálogo de erro aparecer por cima. Opção `MUGEN_ANDROID_BUILD_CORE` removida (o core é sempre construído).
Verificado aqui: fecho de símbolos no host (todos os objetos + stubs + `libSDL.so` do compat, `--no-undefined`): só faltam lua/png/minizip/cgltf/stb (libs estáticas) e `Mugen_SdlProbeMain` (arquivo Android); todas as funções `SDL_*` que o engine chama existem no compat; sem símbolo duplicado. No CI: link ok no NDK. **Não verificado:** carga do `libmugen.so` no aparelho (símbolos indefinidos só aparecem em `dlopen`), o boot do engine, o que o engine faz com `Sound_Init`/fontes/GL stubs, `RENDER_SYSTEM` por padrão (confirmar em `mugen.cfg`: `Video.RenderMode`).
Decisões: D-003 (decisão PARCIAL: stubs temporários até a P4; decisão final de fontes/versões segue pendente).
Pendente / próximos passos: (1) dono: instalar o APK do run 45781733743, tocar **"Start engine (P3b M2)"**; ao voltar ao app o relatório mostra o fim de `mugen.log`; mandar esse texto, o `adb logcat -d -s mugen mugen-sdl SDL SDL/APP AndroidRuntime DEBUG` se puder, e dizer o que apareceu na tela e se o app fechou; se o app **fechar ao abrir** (antes de tocar em qualquer coisa), é o `dlopen` do `libmugen.so`: mandar o logcat (`UnsatisfiedLinkError` diz o símbolo); (2) conforme o resultado, M3 (ciclo de vida: `SDL_ACTIVEEVENT` -> `g_onActivate`/`Events_Poll`, `Timer_Reset`; pausa real com Home) e correção do que o boot mostrar (sem `chars/kfm`, sem áudio e sem TrueType: o engine pode abortar em algum ponto previsível).
Problemas conhecidos / armadilhas: (a) o engine chama `exit(` em caminhos de erro: mataria o processo do app (conferir no log); (b) sem som e sem fontes TrueType (stubs); (c) `SHGetFolderPathA` do `system.c` na plataforma POSIX: já cobre o P3a (conferir `g_systemFontDir`); (d) a sonda do botão antigo continua disponível ("Run SDL 1.2 probe").
Como validar: `cd android && ./gradlew assembleDebug`; instalar por cima (assinatura fixa, D-016); botão "Start engine"; `adb logcat -s mugen mugen-sdl SDL`; o Windows por `workflow_dispatch`.
Arquivos alterados: android/app/src/main/cpp/{mugen_d003_stubs.c,mugen_gl_stubs.c (novos),mugen_p3a_support.c (removido),mugen_sdl_probe.c,mugen_selftest.c,mugen_android_stub.c}, android/app/src/main/java/.../{Native,MainActivity,MugenActivity}.kt, cmake/MugenAndroid.cmake, src/{sdlmain.c,platform/platform_app.c,platform/platform_posix.h}, .github/workflows/android.yml, docs/android-port/{README,03-decisoes,LOG}.md
Arquivos que a PRÓXIMA conversa (M3) precisa receber: README.md, 03-decisoes.md (D-003, D-014, D-015), esta entrada, o texto do `mugen.log` e o logcat do boot, e do código `src/sdlmain.c`, `src/events.c`, `src/system.c` (`System_OnActivate`, `g_onActivate`), `src/timer.c`, `src/main.c`.

### 2026-11-26 · P3b · M1b FECHADA (visual ok) + M1c — engine com os headers do sdl12-compat · conversa P3b #2
Estado: **M1b CONCLUÍDA** (dono: "visual ok", captura de tela: moldura laranja, 8 barras, degradê azul→vermelho, cantos, barra branca, imagem inteira com faixas pretas; observações menores da sonda: o degradê vai de azul à esquerda para vermelho à direita, e o quadrado azul do canto inferior esquerdo some sobre o azul; defeitos do desenho de teste, não do SDL). **M1c CONCLUÍDA (só compilação, sem execução): CI Android verde no commit 7ab414e (run 45753414670, com os testes de host e a contagem dos 81 objetos de `mugen_core`) e `Build` Windows verde no 1ab7835 (run 45753384568, que já tinha as mudanças de `main.c`/`system.c`; o commit seguinte só mexe em `tests/platform`).** O primeiro run do Android (1ab7835) falhou porque `tests/platform/CMakeLists.txt` ainda usava `sdk/include/SDL` sem o `sdl_config_posix.h`; corrigido no 7ab414e (include do sdl12-compat + `SDL_ext`).
Feito (D-015 item 8): `MUGEN_ANDROID_ENGINE_INCLUDES` com `sdl12-compat/include/SDL` no lugar de `sdk/include/SDL`; `src/platform/stubs/SDL_ext/` (`SDL_mixer.h`, `SDL_ttf.h`, cópias); `sdl_config_posix.h` apagado (D-013); `main.c` -> `Mugen_EngineMain` no Android; `sdlmain.c` (ramo Android) = `SDL_main` do engine; `system.c`: `SDL_syswm.h` só no Win32.
Verificado aqui: os 81 `src/*.c` passam em `clang -fsyntax-only` (alvo x86_64 LP64, flags e `-Werror` do CMake, headers do sdl12-compat, shaders embutidos gerados com `cmake -P EmbedShader`); `video.c`, `sdlmain.c`, `system.c`, `events.c`, `main.c` sem avisos novos com `-Wall`. **Não verificado:** compilação com o NDK/bionic (CI), qualquer execução do `SDL_main` do engine, e o Windows (só o ramo Android e um `#include` atrás de `MUGEN_PLATFORM_WIN32` mudaram).
Decisões: D-015 item 8; D-013 (item do `sdl_config_posix.h` marcado como removido).
Pendente: **M2** = D-003 (decidir fonte/versão e incluir SDL_mixer incl. `Mix_QuerySpecEx` do SDL_mixer modificado do original, SDL_ttf + FreeType, SDL_gfx `zoomSurface`, libresample, libmpg123 ou stubs) + ligar `mugen_core` no `libmugen.so`, remover `mugen_p3a` e `mugen_p3a_support.c`, e trocar a sonda pelo `SDL_main` de `sdlmain.c` (o app de diagnóstico passa a iniciar o engine). Depois M3 (ciclo de vida: `SDL_ACTIVEEVENT` -> `Events_Poll`/`g_onActivate`, `Timer_Reset`) e M4 (verificação em execução; também pausa real com Home).
Problemas conhecidos / armadilhas: (1) `exit(` no engine mataria o processo do app; conferir na M2 (`grep -n "exit(" src/*.c`); (2) a flag `SDL_HWSURFACE` não volta na superfície do compat (ver M1b); (3) `RENDER_OPENGL*` pede `SDL_OPENGL` e GL de função fixa: só a P7; o primeiro boot (P5) usa `RENDER_SYSTEM`.
Como validar: igual à M1b (CI Android) e o Windows por `workflow_dispatch`; local: o laço de `clang -fsyntax-only` acima (ver `tools/`? não há script; comando no D-015 item 8).
Arquivos alterados: src/{main.c,sdlmain.c,system.c}, src/platform/{platform_posix.h,sdl_config_posix.h (removido),stubs/SDL_ext/*}, cmake/MugenAndroid.cmake, docs/android-port/{README,03-decisoes,LOG}.md
Arquivos que a PRÓXIMA conversa (M2) precisa receber: README.md, 03-decisoes.md (D-003, D-006, D-015), esta entrada, `cmake/MugenAndroid.cmake`, `src/sound.c`, `src/font.c`, `src/bgm*.c`, `src/wav.c`, `third_party/sdk/include/libresample.h`, `third_party/sdk/def/SDL_mixer.def`.

### 2026-11-26 · P3b · M1b verificada no A065M (relatório do app + logcat do dono)
Estado: **M1b: formato PASS no aparelho** (2 execuções, 0 falhas). Falta a **confirmação visual** do quadro (o dono ainda não disse o que viu) para fechar a M1b e liberar a M1c. APK do run 45750024935 (4e554af); a assinatura fixa já foi usada (instalação por cima: o dono reinstalou o jogo, `data/mugen.cfg`, `data/fight.def`, `sound` agora achados no auto-teste).
Dados (detalhes e decisão em D-002, "Estado na P3b"): 640x480 16 bpp RGB565, `SDL_FillRect`/`SDL_UpperBlit`/alpha/`SDL_Flip` ok, 2ª `SDL_SetVideoMode` ok; driver `Android`; janela passa a **paisagem 1600x720 sozinha** (SDLActivity pede `SENSOR_LANDSCAPE` para janela 640x480; `VIDEORESIZE 1600x720`); `SDL_Flip` 5,6 ms (sem pacing) / 7,0-7,7 ms (60 fps), desenho do quadro de teste 3,5-5,4 ms, 27/720 quadros >20 ms; `BUDGET` OK (11,92) numa execução e OVER (13,11) na outra, limite de 12 ms da sonda (critério da sonda, não do engine).
Esclarecido: o `INFO: pixel format wanted RGB24, got RGBX8888` (logcat, tag `mugen` nível E) é a mensagem do próprio SDL2 Android (`SDL/APP`, tag à parte) que o `Mugen_StdioToLog` capturou do stderr: **informativo**, não é erro do engine.
Não testado ainda: **ir de fato ao segundo plano e voltar** (nesta execução só houve perda/ganho de foco de entrada, `ACTIVEEVENT gain=0/1 state=0x2`, sem `APPACTIVE`, sem pausa da thread; foi assim que a tela perdeu o foco por ~5 s e o loop seguiu). A sonda sai por conta própria depois dos 15 s; o teste de pausa real é da M3 (e pode ser repetido com a sonda: tocar Home durante os 15 s).
Decisões: D-002 atualizada (condição 3: formato ok; custo de apresentação medido; P5 apresenta por textura RGB565 direta). Nenhuma nova.
Próxima: dono responde **o que viu na tela** (8 barras de cor, degradê vermelho→azul, moldura laranja, quadrados nos 4 cantos vermelho/verde/azul/amarelo, barra branca andando, imagem 640x480 inteira com faixas pretas, suave?). Se estiver certo: **M1c** (`video.c`, `sdlmain.c`, `system.c`, `events.c` com os headers do sdl12-compat; trocar `sdk/include/SDL` e `sdl_config_posix.h` de D-013; `SDL_main` do engine no lugar da sonda). Se a imagem estiver errada: parar e decidir D-002 (B).

### 2026-11-26 · P3b · correção do passo de certificado no CI (conversa P3b #2, continuação)
O run do CI no commit 1a4baa6 (log do dono): `assembleDebug` **verde** (0 falha de compilação; inclui `mugen_sdl12_probe.c` e o novo link só com `libSDL.so`), APK assinado com o certificado fixo: **SHA-256 `31fdc9f14e1142b1eb23478df92767faae95bfa145f0dd0d3121d99ce6a396ba`** (= D-016). O passo "Print the APK signing certificate" **falhou por bug do meu script**: `keytool` imprime `SHA256:` precedido de TAB e o `sed` só aceitava espaços (`want` vazio). Corrigido com `[[:space:]]*` (testado: bate). Por causa dessa falha os passos seguintes (inclusive "Check the SDL stack ... M1b") **não rodaram**: continuam sem verificação; o novo run diz.
**Verificado em 4e554af (push feito pela própria conversa, com acesso de escrita concedido via `add_repo`):** CI Android **verde** (run 45750024935): certificado do APK = do keystore (`31fdc9f1...96ba`); passo "Check the SDL stack (M1a/M1b)" ok: `libmugen.so` tem `NEEDED libSDL.so`, **não** tem `NEEDED libSDL2`, exporta `T SDL_main`, tem `U SDL_SetVideoMode`/`SDL_Init`/`SDL_Flip`/`SDL_UpperBlit`/`SDL_MapRGB`/`SDL_PollEvent`, e `libSDL.so` define `SDL_SetVideoMode`/`SDL_Flip`. `Build` Windows **verde** (run 45750274386, `workflow_dispatch`; o workflow `Build` só roda em PR/main/dispatch). **Falta só o aparelho** (passos 2-4 do handoff acima); o APK do artefato do run 45750024935 serve.

### 2026-11-26 · P3b · Passo 0 (assinatura fixa) + M1b (teste SDL 1.2) · conversa P3b #2
Estado: P3b EM ANDAMENTO. **Passo 0: pronto, falta o CI. M1b: código pronto e lógica validada no host; resultado no aparelho PENDENTE; M1c não começada (só segue se a M1b passar no A065M).**
Branch/commit: `android/p3b-sdl` a partir de 14c9db3; commits `android(p3b): ...` em cima (`git log 14c9db3..android/p3b-sdl`). **Sem push** (a conversa não tem credencial): entregue como `git bundle create p3b-m1b.bundle android/p3b-sdl` (base 14c9db3; `git fetch p3b-m1b.bundle android/p3b-sdl:android/p3b-sdl`).
Feito:
- **Passo 0 (D-016):** `android/debug.keystore` (PKCS12, alias `androiddebugkey`, senha `android`, RSA 2048, 100 anos) + `signingConfigs.debug` em `android/app/build.gradle.kts`; o CI roda `apksigner verify --print-certs`, imprime o SHA-256 e **falha** se não for o do keystore. SHA-256 esperado: `31:FD:C9:F1:4E:11:42:B1:EB:23:47:8D:F9:27:67:FA:AE:95:BF:A1:45:F0:DD:0D:31:21:D9:9C:E6:A3:96:BA`. Release (P12): chave própria em GitHub Secrets, nunca no repo.
- **M1b:** `mugen_sdl12_probe.c/.h` (objeto `mugen_sdl12_probe`, só os headers do sdl12-compat): `SDL_SetVideoMode(640,480,16,SDL_HWSURFACE)`; confere 640x480, 16 bpp/2 bytes, máscaras `0xF800/0x07E0/0x001F`, ponteiro e pitch; `SDL_MapRGB` (RGB565), escrita direta, `SDL_FillRect`, `SDL_UpperBlit` de `SDL_CreateRGBSurface` 16 bpp com e sem `SDL_SRCALPHA`; desenha o quadro de teste direto nos pixels e apresenta com `SDL_Flip` por 15 s de primeiro plano (3 s sem pacing para medir o custo de um `SDL_Flip`, depois 12 s a 60 fps com quadros atrasados contados); registra eventos `SDL_ACTIVEEVENT`/`SDL_QUIT`/mouse (toque chega como mouse); depois da pausa confere que a superfície continua a mesma, 16 bpp; chama `SDL_SetVideoMode` de novo com `HWSURFACE|DOUBLEBUF` (como o `video.c`). Linhas `ok`/`FAIL`, `BUDGET: ... OK|OVER` (draw + flip <= 12 ms de 16,7) e `M1b RESULT: PASS|FAIL` em `sdl-probe.txt` e no logcat `mugen-sdl`.
- **Achado que mudou o desenho (D-015 item 5b):** `libSDL2.so` e `libSDL.so` exportam os mesmos nomes `SDL_*`; com `libSDL2.so` no `NEEDED` de `libmugen.so` (M1a) o código SDL 1.2 ligaria no SDL 2. `libmugen.so` agora liga **só `libSDL.so`**; a fase SDL 2 da sonda saiu (já verificada na M1a). `mugen_sdl_probe.c` virou só o `SDL_main` (sem header SDL; pasta de dados por `dlsym` no `libSDL2.so` já carregado). CI: confere `NEEDED libSDL.so`, ausência de `NEEDED libSDL2`, `U SDL_Init/SetVideoMode/Flip/UpperBlit/MapRGB/PollEvent` em `libmugen.so` e `T SDL_SetVideoMode/Flip` em `libSDL.so`.
- App: botão "Run SDL 1.2 probe (P3b M1b, 15 s)".
Verificado aqui (sem NDK/aparelho): a sonda compila com `gcc -Wall -Wextra` contra os headers do sdl12-compat e **roda** no host (SDL2 podado + `SDL12_compat.c` do repo, `SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software`): `M1b RESULT: PASS (0 failed checks)`, 16 bpp RGB565, blit opaco `0xf800`, alpha 128 `0x7800`, 60,5 fps pacing. Os tempos do host não valem para o Mali. **Não verificado:** compilação com o NDK, carga no aparelho, o formato real da textura do renderer GLES2 (o compat converte 16 bpp para o formato da textura a cada `SDL_Flip`, é o custo a medir), quadro visível e letterbox, pausa/retomada pela API 1.2, que o `libSDL.so` não consiga ligar `SDL_*` do SDL 2 por engano. Windows: não tocado (só `android/`, `cmake/MugenAndroid.cmake`, `.github/workflows/android.yml`, `third_party` intacto, docs).
Decisões tomadas (ids em 03-decisoes.md): D-016 (nova); D-015 item 5b (emenda); D-002 (estado da condição 3).
Pendente / próximos passos (em ordem):
1. Dono: aplicar o bundle, push de `android/p3b-sdl`, e mandar do **CI Android**: o passo "Print the APK signing certificate" (SHA-256; deve bater com o de D-016 e ser igual em todo run) e o passo "Check the SDL stack in the APK (P3b M1a/M1b)"; e o resultado do **Build Windows**.
2. Dono: **desinstalar o APK antigo uma vez** (a chave mudou; apaga `Android/data/<pacote>`: antes, `adb pull /sdcard/Android/data/io.github.thalyson42.mugen/files` guarda o jogo), instalar o novo e **refazer o `adb push` do jogo** (conferir `data/mugen.cfg` e `data/fight.def`, que faltaram no último relatório). Dali em diante instalar por cima funciona.
3. Dono: tocar "Run SDL 1.2 probe", deixar os 15 s, **na 2a vez ir ao segundo plano e voltar**; colar o relatório do app (`sdl-probe.txt`) e `adb logcat -d -s mugen-sdl mugen SDL SDL/APP` do período; dizer **o que viu na tela** (8 barras de cor em cima, degradê vermelho→azul embaixo, moldura laranja, quadrados nos cantos vermelho/verde/azul/amarelo, barra branca andando; a imagem 640x480 inteira, com faixas pretas) e se a barra andou suave.
4. Coordenadora: se `M1b RESULT: PASS` e `BUDGET: ... OK` e a imagem estiver certa, seguir **M1c** (`video.c`, `sdlmain.c`, `system.c`, `events.c` com os headers do sdl12-compat, `sdlmain.c` com `SDL_main`; trocar `sdk/include/SDL` e `sdl_config_posix.h` de D-013 por `third_party/sdl12-compat/include/SDL`). Se `FAIL` ou `BUDGET: OVER`: parar e decidir D-002 (B) (ou otimizar a apresentação: a conversão 16->32 bpp no compat, textura em RGB565 direta).
Problemas conhecidos / armadilhas:
- A superfície que o compat devolve **não tem a flag `SDL_HWSURFACE`** (`flags 0x01000000`, PREALLOC) e `hw_available=0`: o `video.c` tolera (tenta de novo sem `HWSURFACE` só se der NULL), mas qualquer teste de `flags & SDL_HWSURFACE` no engine dará falso.
- `SDL_PumpEvents` só trabalha na thread do `SDL_SetVideoMode` (a do `SDL_main`); o engine tem de manter vídeo e eventos nela.
- Sem `SDL_VIDEO_VSYNC` no ambiente o compat não pede vsync ao renderer: o pacing é o do engine (`Timer_WaitFrame`) mais o que o EGL impuser; a sonda mede os dois.
- O compat só desenha pela lista de textura do renderer (`texture_formats[0]`); se for 32 bpp, cada `SDL_Flip` converte 640x480 de 16 para 32 bpp na CPU.
- A janela continua em retrato 720x1600 (orientação é da M4); o compat faz letterbox com `SDL_RenderSetLogicalSize`.
- `SDL_Quit` do 1.2 é chamado no fim do teste; depois disso `SDL_main` retorna e o `SDLActivity` encerra.
Como validar:
- Host: `cmake -S third_party/SDL2 -B /tmp/b2 -G Ninja -DSDL_TEST=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_PULSEAUDIO=OFF -DSDL_PIPEWIRE=OFF -DSDL_ALSA=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_HIDAPI=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_STATIC=OFF -DSDL_CCACHE=OFF && cmake --build /tmp/b2`; `gcc -shared -fPIC -w -D_REENTRANT -Ithird_party/SDL2/include third_party/sdl12-compat/src/SDL12_compat.c -o /tmp/h/libSDL.so -ldl`; um `main` que chama `Mugen_Sdl12ModeTest(puts-like, 5)`; `gcc -I third_party/sdl12-compat/include/SDL -I android/app/src/main/cpp mugen_sdl12_probe.c main.c -L/tmp/h -lSDL`; `LD_LIBRARY_PATH=/tmp/b2:/tmp/h SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./probe 5`.
- Android: `cd android && ./gradlew assembleDebug`; `adb install -r app/build/outputs/apk/debug/app-debug.apk`; botão "Run SDL 1.2 probe"; `adb logcat -s mugen-sdl mugen`. Windows: `tools\msvc_env.bat cmake --preset x86-release` e `cmake --build --preset x86-release` (não deve mudar nada).
Arquivos alterados: android/debug.keystore (novo), android/app/build.gradle.kts, android/app/src/main/cpp/{mugen_sdl_probe.c,mugen_sdl12_probe.c,mugen_sdl12_probe.h}, android/app/src/main/java/.../MainActivity.kt, cmake/MugenAndroid.cmake, .github/workflows/android.yml, docs/android-port/{README,03-decisoes,LOG}.md
Arquivos que a PRÓXIMA conversa (M1c) precisa receber: README.md, 03-decisoes.md (D-002, D-013, D-015, D-016), esta entrada, o relatório `sdl-probe.txt` e o logcat `mugen-sdl`, o log do CI Android (passos do SHA-256 e do SDL); do código `cmake/MugenAndroid.cmake`, `android/app/src/main/cpp/mugen_sdl12_probe.c`, e para a M1c `src/video.c`, `src/sdlmain.c`, `src/system.c`, `src/events.c`, `src/platform/sdl_config_posix.h`.

### 2026-11-26 · P3b · M1a verificada pela coordenadora
Estado: **M1a CONCLUÍDA**. P3b continua EM ANDAMENTO (M1b, M2, M3, M4 pendentes). Branch `android/p3b-sdl` (continua aberta; PR para `android/main` só no fim da P3b).
Verificado: CI Android e `Build` Windows **verdes no commit 567cf4a** (runs 45727880642 e 45728418079): passo "Check the SDL stack in the APK" ok (`libSDL2.so`/`libSDL.so`/`libmugen.so`, `SDL_main` exportado, `libSDL.so` não liga `libSDL2.so`, sem o nome `libSDL2-2.0.so.0`), 0 avisos no `assembleDebug`, Windows 153/153, testes de host 100%.
No A065M (logcat `mugen`/`mugen-sdl`): auto-teste da P3a `19 checks, 0 failed` (pasta de dados case-insensitive, cache do app case-sensitive; `Timer_WaitFrame` 0 atrasados, 2% de CPU da thread; overshoot de `nanosleep(2 ms)` 58-302 us).
SDL probe: `SDL_main entered (SDL2 2.32.10, platform Android)`, driver `Android`, display 720x1600 @ 60 Hz, janela 720x1600, renderer `opengles2` (max texture 16383), **1203 quadros em 20019 ms = 16,6 ms/quadro**. Ciclo de vida chega na ordem certa: `FOCUS_LOST` -> `MINIMIZED` -> `APP_WILLENTERBACKGROUND` -> `APP_DIDENTERBACKGROUND`; na volta `WILLENTERFOREGROUND` -> `DIDENTERFOREGROUND` -> `RESTORED` -> `FOCUS_GAINED`. Mesmo PID durante os ciclos (app não morreu). A 2a execução não chegou a `probe time is over` porque o tempo em primeiro plano somou ~15 s (< 20 s) antes do fim da captura: não é falha.
Pontos para a M1b/M4:
- O formato do display aparece como `RGB565` na 1a execução e `RGBX8888` na 2a; o log tem `INFO: pixel format wanted RGB24, got RGBX8888` (tag `mugen`, nível E, thread diferente) a cada retomada; provavelmente informativo, **não confirmado** quem emite. Conferir que `SDL_SetVideoMode(...,16,...)` entrega uma superfície 16 bpp pela API 1.2 (condição de D-002).
- A janela sai em **retrato** (720x1600); o jogo é paisagem. Decidir a orientação na M4.
- No último auto-teste, `data\mugen.cfg` e `data\fight.def` deram **not found** (antes, em 25/11 16:06, tinham sido achados); `chars`, `stages` e `font` foram achados. Provável causa: reinstalar o APK apaga `Android/data/<pacote>` e o jogo foi copiado de novo só em parte. **Conferir** com `adb shell ls /sdcard/Android/data/io.github.thalyson42.mugen/files/data` e refazer o `adb push` se faltar; a M2/M3 precisa de `data/mugen.cfg` e `data/fight.def`.
Próxima: M1b (ver 02-fases/LOG da M1a): `SDL_SetVideoMode(640,480,16,SDL_HWSURFACE)` com um quadro visível pela API SDL 1.2; se falhar, parar e decidir D-002 (B).

### 2026-11-25 · P3b · M1a — SDL2 + sdl12-compat vendorizados, SDLActivity e SDL_main · conversa P3b #1
Estado da fase: P3b EM ANDAMENTO. **M1a: código pronto, CI Android e Build Windows ainda não rodaram; aparelho não testado.** M1b não foi começada (depende do resultado da M1a no aparelho).
Branch/commit: android/p3b-sdl (a partir de android/main @ a402e5b), 3 commits `android(p3b): ...` (vendorização, integração, docs; `git log android/main..android/p3b-sdl`). **Sem push** (a conversa não tem credencial): entregue como `git format-patch` (3 arquivos; `git am`; o primeiro tem ~12 MB por causa do SDL2).
Feito:
- `third_party/SDL2` = release-2.32.10 (`5d24957`), `third_party/sdl12-compat` = `e5fdbd3`; só `src/`, `include/`, `cmake/`, `CMakeLists.txt` e os Java do SDLActivity (SDL2); poda e patches em cada `README-mugen.md`. Patches: `libSDL2.so` em `SDL12_compat.c` (`__ANDROID__`); `mHIDDeviceManager = null` em `SDLActivity.java` (SDL2 sem HIDAPI, para não precisar de C++). Versões e decisões em **D-015**.
- `cmake/MugenAndroid.cmake`: `add_subdirectory(SDL2)` (→ `libSDL2.so`), alvo `SDL12` (→ `libSDL.so`), `mugen_sdl_probe` (objeto com `SDL_main`, único a ver os headers do SDL2), `libmugen.so` liga os dois com `LINK_ONLY` (nenhum header SDL entra nos `.c` do engine).
- App: `MugenActivity : SDLActivity` (libs `SDL2`, `SDL`, `mugen`), entrada no manifest, `sourceSets` do Gradle para os Java do SDL2, botão "Run SDL probe (P3b, 20 s)" no `MainActivity`, que mostra `sdl-probe.txt` ao voltar.
- `mugen_sdl_probe.c` (`SDL_main`, API SDL2): abre janela fullscreen + renderer com vsync, pinta cor/barra por 20 s, registra no logcat (tag `mugen-sdl`) versão, driver de vídeo, modo do display, tamanho da janela, renderer, eventos de ciclo de vida (`APP_*`, `WINDOWEVENT`, `RENDER_*_RESET`) e ms/quadro; escreve o mesmo em `<pasta de dados>/sdl-probe.txt`.
- CI (`android.yml`): novo passo confere no APK `libSDL2.so`/`libSDL.so`/`libmugen.so`, as classes `SDLActivity` e `MugenActivity` no dex, `SDL_main` exportado, `NEEDED` de `libmugen.so`, que `libSDL.so` **não** liga `libSDL2.so` e que tem o nome `libSDL2.so` (e não `libSDL2-2.0.so.0`).
Verificado aqui (sem NDK/aparelho): o SDL2 podado configura e compila inteiro no Linux (cmake 4.4/ninja, gcc; sem X11/Wayland/áudio de sistema, só para provar que a poda não quebrou referências do CMake); `SDL12_compat.c` compila no gcc e, com `-D__ANDROID__`, o objeto contém `libSDL2.so` e não o nome antigo; `mugen_sdl_probe.c` passa em `gcc -fsyntax-only -Wall -Wextra -D__ANDROID__` contra os headers do SDL2. **Não verificado:** SDL2 com o NDK r27, Kotlin/Gradle/manifest, carga das libs no aparelho, janela. O Build Windows não é tocado (só `third_party/SDL2|sdl12-compat` novos, `android/`, `cmake/MugenAndroid.cmake`, `.github/workflows/android.yml`, docs).
Decisões tomadas (ids em 03-decisoes.md): D-015.
Pendente / próximos passos (em ordem):
1. Dono: aplicar os patches, dar push de `android/p3b-sdl` e mandar o resultado do **CI Android** (log do passo `assembleDebug` e do passo "Check the SDL stack in the APK") e do **Build Windows**. Pontos prováveis de falha: SDL2 + NDK (`cpu-features.c`, `-marm`), `getLibraries` em Kotlin, `compileSdk`/Java do SDL2.
2. Dono: instalar o APK no A065M, tocar "Run SDL probe (P3b, 20 s)", **deixar rodar os 20 s e na segunda vez ir ao segundo plano e voltar**; colar o relatório do app (aparece ao voltar) e, se possível, `adb logcat -d -s mugen-sdl mugen SDL SDL/APP` do período. Esperado: `SDL_main entered`, `video driver: android`, `renderer: opengles2` (ou outro), janela 720x1600 (ou o tamanho do display), `presented N frames ... ms/frame` perto de 16,7, `SDL_main done`, e o app de diagnóstico de volta.
3. Só então M1b (`SDL_SetVideoMode(640,480,16,SDL_HWSURFACE)` com quadro visível pela API 1.2, no mesmo `SDL_main`/arquivo de teste de outro objeto que veja os headers do SDL 1.2). Se M1b falhar: parar e decidir a reversão para (B) (D-002).
Problemas conhecidos / armadilhas:
- `libSDL.so` tem construtor que **aborta** o processo se não achar `libSDL2.so`; isso também derruba o app de diagnóstico (que carrega `libmugen.so`, que depende de `libSDL.so`). Se o app fechar na hora ao abrir, é isso: logcat `mugen-sdl`/`DEBUG`.
- O patch de `SDLActivity.java` (HID) precisa ser reaplicado ao atualizar o SDL2.
- O relatório antigo `sdl-probe.txt` é apagado ao tocar o botão; se o probe morrer antes de escrever, o app diz isso.
- Desinstalar o app apaga `Android/data/<pacote>` (e o jogo copiado).
- A tela é fullscreen sem `screenOrientation` fixo; a orientação segue o sensor (a decisão de retrato/paisagem fica para a M4).
Como validar:
- Host (poda do SDL2): `cmake -S third_party/SDL2 -B /tmp/b2 -G Ninja -DSDL_TEST=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_PULSEAUDIO=OFF -DSDL_PIPEWIRE=OFF -DSDL_ALSA=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_HIDAPI=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_STATIC=OFF -DSDL_CCACHE=OFF && cmake --build /tmp/b2`.
- Android: `cd android && ./gradlew assembleDebug`; `adb install -r app/build/outputs/apk/debug/app-debug.apk`; botão "Run SDL probe"; `adb logcat -s mugen-sdl mugen`.
- Windows: `tools\msvc_env.bat cmake --preset x86-release` e `cmake --build --preset x86-release` (não deve mudar nada).
Arquivos alterados: third_party/SDL2/** e third_party/sdl12-compat/** (novos), cmake/MugenAndroid.cmake, android/app/build.gradle.kts, android/app/src/main/{AndroidManifest.xml,cpp/mugen_sdl_probe.c,java/.../MainActivity.kt,java/.../MugenActivity.kt}, .github/workflows/android.yml, docs/android-port/{README,03-decisoes,LOG}.md
Arquivos que a PRÓXIMA conversa (M1b) precisa receber: README.md, 03-decisoes.md (D-002, D-015), esta entrada, o log do CI Android e o relatório do app (`sdl-probe.txt`); do código, `android/app/src/main/cpp/mugen_sdl_probe.c` e `cmake/MugenAndroid.cmake`.

### 2026-11-25 · P3a · verificação no CI e no A065M (conversa P3 #1, continuação)
Estado da fase: P3a **CONCLUÍDA** (auto-teste corrigido confirmado no A065M, ver "Fechamento" abaixo).
Branch/commit: android/p3-plataforma @ 8c133fb (push pelo dono via `git am`) + commit de correção desta entrada.
Verificado:
- CI: `android.yml` verde (`assembleDebug` 1m35; testes de host passam no runner; `mugen_core` = 81 objetos; APK só `arm64-v8a`; `libmugen.so` exporta `initPlatform`/`platformSelfTest`/`testError`). `Build` Windows verde (153/153).
- A065M (Android 16): app abre, diretório de dados `/storage/emulated/0/Android/data/io.github.thalyson42.mugen/files`, `mugen.log` criado pelo `Log_Init` real, `char` com sinal no `libmugen.so`, `File_Find`/`File_Exists` OK. Com o M.U.G.E.N copiado por `adb push`: `data\mugen.cfg`, `data\fight.def`, `chars`, `stages`, `font` achados. O botão "Copy report" apareceu (o `fitsSystemWindows` resolveu) e o diálogo de erro funciona (bytes não-UTF-8 viram `?`).
- Tempo no A065M: `nanosleep(2 ms)` estoura 58–118 µs (média 70–89); `Timer_WaitFrame` 120 quadros a 60 fps = 1983,3–1983,5 ms (ideal 1983,3), 0 atrasados. O "cpu 109–117%" da primeira versão contava as threads do GL do app (`CLOCK_PROCESS_CPUTIME_ID`); agora mede só a thread.
Achado: **o armazenamento emulado (`/storage/emulated/0`) ignora a caixa**; o resolvedor nem precisa agir ali (o `stat` do caminho como está já acha). As 2 falhas do auto-teste eram suposição minha (esperava a grafia corrigida e a ausência de `SOUND`), não bug. O auto-teste agora detecta o tipo de sistema de arquivos e roda também na pasta de cache do app (case-sensitive, caminhos absolutos). Onde o resolvedor realmente importa: `filesDir` (fallback), e qualquer pasta que a P11 copie para o armazenamento interno.
Fechamento (2026-11-25, A065M + `android.yml` do commit 45a4c53): auto-teste `RESULT: 19 checks, 0 failed` (19 e não 20: onde o sistema de arquivos ignora a caixa, a checagem "sem segundo diretório" é pulada). Pasta de dados detectada como case-INSENSITIVE, cache do app como case-sensitive, ambos 100%. Com o M.U.G.E.N 1.1b1 copiado por `adb push`: `data\mugen.cfg`, `data\fight.def`, `chars`, `stages`, `font` achados (`sound` não existe na raiz do 1.1b1); 15 entradas na raiz. `nanosleep(2 ms)` estoura 60–100 µs; `Timer_WaitFrame` 120 quadros = 1983,3 ms, 0 atrasados, 2% de CPU na thread. CI: `BUILD SUCCESSFUL`, 81 objetos de `mugen_core`, `libmugen.so` contém `Mugen_fopen`, `Mugen_ResolvePath`, `Timer_WaitFrame`, `Log_Init`, `File_Find`.
Armadilha de teste: desinstalar o app apaga `Android/data/<pacote>`; refazer o `adb push` depois de reinstalar.
Pendente (o item 1 original foi cumprido):
1. ~~Reinstalar o APK com a correção~~ e colar o relatório: esperado `RESULT: 20 checks, 0 failed`, com "case-INSENSITIVE" para a pasta de dados e "case-sensitive" para o cache.
2. `TIMER_SPIN_NS` (0,5 ms) está folgado frente ao estouro medido (<0,12 ms); pode cair para 0,25 ms na P5 se o consumo importar.
3. Conferir no `android.yml` que o passo 10 acha a cópia sem strip e lista `Mugen_fopen`, `Timer_WaitFrame`, `Log_Init`, `File_Find` (antes imprimiu `nm: '': No such file`).
4. P3b.

### 2026-11-25 · P3a — Plataforma sem SDL · conversa P3 #1
Estado da fase: EM ANDAMENTO (código e testes de host prontos; **CI Android e auto-teste no aparelho ainda não rodaram**). P3 foi dividida em P3a/P3b (ver 02-fases.md).
Branch/commit: android/p3-plataforma @ <hash do push; ver `git log`>
Feito:
- `src/platform/platform_path.c` (novo): `Mugen_fopen`/`Mugen_ResolvePath`/`MUGEN_PATH`, `\`→`/` e caixa ignorada com cache de diretório (regras em D-014); `fopen` do engine redirecionado em `platform_posix.h`; `unzOpen`, `TTF_OpenFont` e `luaL_loadfile` com `MUGEN_PATH`.
- `src/platform/platform_app.c` (novo): diretório de dados (`Mugen_SetDataDir` = chdir), `Mugen_LogWrite` (logcat), `Mugen_StdioToLog`, `Mugen_ShowError`/gancho, `Mugen_SleepNs`.
- `timer.c` (espera de quadro Android), `log.c` (espelha o log de status no logcat), `error.c` (`Error_ShowDialog` → `Mugen_ShowError`).
- CMake: `MUGEN_ANDROID_ENGINE_FLAGS` (inclui `-fsigned-char`) em todos os alvos, `mugen_platform`, `mugen_p3a` (temporário) e `libmugen.so` ligando ambos. JNI: `initPlatform`, `platformSelfTest`, `testError`, `showError` (Kotlin, AlertDialog). App: define o diretório de dados, roda o auto-teste em thread, botão "Test error dialog", `fitsSystemWindows` (tentativa de corrigir o botão "Copy report" escondido).
- `tests/platform` (novo, só host): roda `timer.c`, `log.c`, `file.c` reais + a plataforma. CI roda no `android.yml`; contagem de objetos de `mugen_core` agora >= 81.
- D-002 **decidida** (A, condicional), D-005 **decidida** (C agora, A na P11), D-014 nova, achados para D-003 (ver 03-decisoes.md).
Verificado (aqui, sem NDK/aparelho): testes de host 73 verificações, 0 falhas, no clang e no gcc com ASan+UBSan, e TSan sem avisos; `mugen_core` (81 `src/*.c`) compila com `fopen` redirecionado pelo CMake real; as sources novas compilam sem avisos (`-Wall -Wextra`); o mesmo auto-teste do aparelho rodou no host contra uma pasta de jogo falsa (11/11). Não verificado: NDK/Gradle/Kotlin (nunca compilados aqui), JNI (`AttachCurrentThread` usa a assinatura do NDK, `JNIEnv**`), Windows (só por inspeção: nos arquivos compartilhados o Windows só ganha `MUGEN_PATH(p)` = `(p)`).
Decisões tomadas (ids em 03-decisoes.md): D-002, D-005, D-014.
Pendente / próximos passos (em ordem):
1. Push feito; **conferir `android.yml` e `Build` Windows verdes** (primeira vez que o `libmugen.so` liga `mugen_p3a`; se faltar símbolo, é o `mugen_p3a_support.c`).
2. Instalar o APK no A065M, tocar nada: o relatório do auto-teste aparece na tela; copiar e colar aqui. Para o teste de arquivos: `adb push <M.U.G.E.N>/. /sdcard/Android/data/io.github.thalyson42.mugen/files/` e reabrir o app (deve listar `data\mugen.cfg`, `chars` etc. achados). Tocar "Test error dialog" e confirmar o diálogo.
3. Registrar o número de "Timer_WaitFrame ... cpu %" e o `sleep(2 ms) overshoot` do A065M (calibra `TIMER_SPIN_NS`, hoje 0,5 ms).
4. P3b (02-fases.md).
Problemas conhecidos / armadilhas:
- `mugen_p3a` e `mugen_p3a_support.c` definem globais que também estão em `globals.c`: **não ligar junto com `mugen_core`**.
- Auto-teste grava `mugen.log` na pasta de dados (sobrescreve um existente).
- `remove`/`rename`/`freopen` ainda sem resolução de caixa (P3b). Letras não-ASCII não são igualadas (D-014).
- Se o `getExternalFilesDir` não for navegável no gerenciador de arquivos do aparelho, usar adb (D-005).
- O fix `fitsSystemWindows` para "Copy report" é palpite: confirmar no aparelho.
- O código baixado do `sdl12-compat` (spike) ficou fora do repo; nada dele foi copiado.
Como validar:
- Host: `cmake -S tests/platform -B build/platform-tests -G Ninja && cmake --build build/platform-tests && ctest --test-dir build/platform-tests --output-on-failure` (esperado: `73 checks, 0 failed`).
- Android: `cd android && ./gradlew assembleDebug`; `adb install -r app/build/outputs/apk/debug/app-debug.apk`; abrir "MUGEN (diag)"; `adb logcat -s mugen mugen-diag`. Esperado no relatório: `RESULT: N checks, 0 failed` e `char is signed ... [OK]`.
- Windows: `tools\msvc_env.bat cmake --preset x86-release` e `cmake --build --preset x86-release`.
Arquivos alterados: src/platform/{platform_path.c,platform_app.c,platform_posix.h,platform_win32.h}, src/{timer,log,error,font,select,stream,luaapi}.c, cmake/MugenAndroid.cmake, android/app/src/main/{cpp/mugen_android_stub.c,cpp/mugen_selftest.c,cpp/mugen_p3a_support.c,java/.../Native.kt,java/.../MainActivity.kt,AndroidManifest.xml}, tests/platform/**, .github/workflows/android.yml, docs/android-port/{README,01,02,03,LOG}.md
Arquivos que a PRÓXIMA conversa (P3b) precisa receber: README.md, 03-decisoes.md (D-002, D-003, D-013, D-014), esta entrada, o log do CI Android, o relatório do auto-teste do aparelho, e os de "Levar" da P3b em 02-fases.md.

### 2026-11-25 · P2 — Portabilidade do código · conversa 1
Estado da fase: CONCLUÍDA (fechamento: run #9 do `android.yml` verde com o passo que exige >= 82 objetos de `mugen_core`; `Build` Windows verde no lote 2, 81 objetos, sem avisos). O Windows só foi verificado por compilação.
Branch/commit: android/p2-portabilidade. Entregue em dois lotes (patch aplicado pelo dono com `git am`, a conversa não tinha credencial de push): lote 1 = camada de plataforma + código; lote 2 = avisos de 64 bits, alvo CMake e docs.
Feito: D-012 e D-013 (ver 03-decisoes.md). `src/platform/` (platform.h, platform_win32.h, platform_posix.h/.c, sdl_config_posix.h, stubs/); macros `MUGEN_*` em 26 arquivos; `windows.h` isolado; Win32 puro atrás de `MUGEN_PLATFORM_WIN32`;
  `MUGEN_ASSERT_SIZE` só no Win32; `Ftol64`/`Trunc64`; campos ponteiro-em-`int` corrigidos; alvo `mugen_core` no CMake Android.
Verificado: lote 1: `Build` Windows verde (153/153, sem avisos do MSVC) e `android.yml` verde (mas só compilava o stub da P1). Lote 2: 81/81 `src/*.c` compilam com clang `--target=aarch64-linux-gnu`
  (proxy local: headers glibc em vez de bionic, sem NDK), pelo CMake real (`mugen_core`), sem avisos de ponteiro↔int. **O CI Android com o NDK ainda não rodou o lote 2.**
Pendente (não bloqueia a P3):
1. Confirmar que o Windows continua idêntico em comportamento (só compilou até aqui). Se houver como rodar o `mugen.exe`, comparar o log de inicialização.
2. Revisar os usos de `Trunc64`/`Ftol64` e de `float`/`double` dependentes de x87 antes da P5 (R2).
Problemas conhecidos / armadilhas:
- `char` do arm64 é sem sinal; `-fsigned-char` está no alvo `mugen_core` e **tem de ir também para o `libmugen.so`** quando `mugen_core` for linkado (P3).
- `int64_t` é `long` no LP64: usar `MUGEN_INT64`/`long long`, nunca `int64_t`, onde o código declara `long long`.
- Os stubs de GL/SDL/libresample (D-013) e a `platform_posix` são provisórios: não os trate como a camada final.
- `Video_SetFullscreen`, o diálogo de erro e o ícone da janela no Android são mínimos (TODO P3); o plugin BGM `.dll` não carrega (P4).
- `sizeof` de várias structs muda no arm64 (ponteiros de 8 bytes); nada deve depender dos offsets do binário de 32 bits fora dos asserts do Windows.
Como validar: Windows: `tools\msvc_env.bat cmake --preset x86-release` e `cmake --build --preset x86-release`. Android: `cmake --preset android-arm64-debug && cmake --build --preset android-arm64-debug --target mugen_core`
  (ou o job `android.yml`: `assembleDebug` agora compila os 81 `src/*.c` + `platform_posix.c`).
Arquivos alterados: src/** (~50 arquivos), src/platform/** (novo), CMakeLists.txt, cmake/MugenAndroid.cmake, .github/workflows/android.yml (passo que conta os objetos), docs/android-port/{README,02-fases,03-decisoes,LOG}.md
Próxima: P3 — Camada de plataforma. Levar: README.md e 03-decisoes.md (docs/android-port), esta entrada do LOG.md e os arquivos de `02-fases.md` (P3): `src/video.c`, `system.c`, `sdlmain.c`, `main.c`, `events.c`, `frame.c`, `gameloop.c`, `timer.c`, `file.c`, `stream.c`, `ini.c`, `log.c`, `error.c`, `config.c`, `cmdline.c`, `src/platform/*`.

### 2026-11-24 · P1 · fechamento pela coordenadora
P1 **CONCLUÍDA**. Verificado: CI Android (`assembleDebug`, arm64) verde; `Build` Windows verde no PR; APK instalado e executado no aparelho de teste, relatório em D-010.
Pendente menor (não bloqueia): o app de diagnóstico não mostra o botão "Copy report" no aparelho (o texto aparece e dá para copiar manualmente); corrigir quando mexer no app.
Próxima: P2 — Portabilidade do código. Levar: `src/mugen.h`, `src/game.h`, `src/ftol.h` e a lista de structs com `MUGEN_ASSERT_SIZE`.

### 2026-11-24 · P1 — Build Android · conta (dono do repo) · conversa 1
Estado da fase: EM ANDAMENTO (código escrito; **não validado** no CI nem no aparelho)
Branch/commit: android/p1-build @ e2b42f4 (código) — o commit seguinte só adiciona esta entrada do LOG. **Push não feito** (ver abaixo).
Feito:
- `CMakeLists.txt`: ramo `ANDROID` (exige `arm64-v8a`, define `MUGEN_PLATFORM_ANDROID`, inclui `cmake/MugenAndroid.cmake`, `return()` antes do alvo `mugen.exe`);
  `RC` virou `enable_language(RC)` dentro de `if(MSVC)`.
- `cmake/MugenAndroid.cmake`: lua51, png12, minizip, cgltf, stb_image (de `third_party/`), zlib do NDK, e `libmugen.so` vazio (`android/app/src/main/cpp/mugen_android_stub.c`).
  GLEW e import-libs `.def` ficam fora do caminho Android.
- `CMakePresets.json`: `android-arm64-debug|release` (usa `$env{ANDROID_NDK_HOME}`).
- `android/`: Gradle 8.9 + AGP 8.7.3, `abiFilters arm64-v8a`, `externalNativeBuild` apontando para o `CMakeLists.txt` da raiz; wrapper (jar/gradlew do repo gradle/gradle v8.9.0).
- App de diagnóstico (`MainActivity.kt`): modelo/SoC/Android/ABI, RAM, GLES (`glGetString`), features Vulkan do sistema, tela/Hz, versões das libs do `libmugen.so`; botão "Copy report".
- `.github/workflows/android.yml`: `assembleDebug` + checagem de que o APK só tem `arm64-v8a` + artefato.
- `03-decisoes.md`: D-011 (nova), notas de progresso em D-003 e D-004. D-002 e D-003 **não** foram resolvidas.
Decisões tomadas (ids em 03-decisoes.md): D-011. Notas em D-003/D-004 (continuam abertas/propostas).
Pendente / próximos passos (em ordem):
1. Dar push de `android/p1-build` e abrir PR rascunho; **conferir o CI Windows (`build.yml`) verde** e o `android.yml` verde.
2. Corrigir o que o CI Android acusar (nada foi compilado com o NDK/Gradle até aqui).
3. Instalar o APK no Galaxy A06 5G, copiar o relatório e registrá-lo em D-010 (Android, ABI, GLES, tela, RAM).
4. Vulkan: versão/extensões de dispositivo não são lidas na P1 (só as features do sistema); ler via chamada nativa na P8 ou antes.
5. Fechar D-004 (targetSdk exigido pela Play) antes da P12.
6. P3: spike de D-002 e decisão de D-003 (SDL/mixer/ttf/gfx/libresample/mpg123 ainda fora do build).
Problemas conhecidos / armadilhas:
- Sem NDK, Android SDK, Gradle nem push na conversa: só foi verificado que o ramo ANDROID configura e que lua/libpng/minizip/cgltf/stb compilam com **gcc x86_64 do host**
  (`cmake -DANDROID=ON -DANDROID_ABI=arm64-v8a`, só os 5 alvos de biblioteca). O `libmugen.so`, o JNI, o Kotlin e o Gradle nunca foram compilados.
- O build Windows **não foi rodado**; a mudança de `project(... C RC)` para `enable_language(RC)` em `if(MSVC)` é a que mais merece olho no CI.
- O JNI do stub depende do nome `io.github.thalyson42.mugen.Native` (Kotlin `object` com `@JvmStatic external`); se renomear o pacote, renomear a função C.
- `setEGLContextClientVersion(3)` no app de diagnóstico: em aparelho sem GLES 3 o contexto falha (o A06 5G deve ter).
- `CMakePresets.json` foi reserializado (formatação de blocos antigos mudou no diff, conteúdo igual).
Como validar (comandos exatos / cenários):
- Windows: `tools\msvc_env.bat cmake --preset x86-release` e `cmake --build --preset x86-release` (ou o job `Build`).
- Android: `export ANDROID_NDK_HOME=.../ndk/27.2.12479018 && cmake --preset android-arm64-debug && cmake --build --preset android-arm64-debug` (gera `build/android-arm64-debug/libmugen.so`);
  `cd android && ./gradlew assembleDebug` → `android/app/build/outputs/apk/debug/app-debug.apk`; `adb install -r` no A06 5G e abrir "MUGEN (P1 diag)"; `adb logcat -s mugen mugen-diag`.
- Esperado no relatório: "64-bit pointers", Lua 5.1.4, libpng 1.2.38, ro.product.cpu.abi = arm64-v8a.
Arquivos alterados: CMakeLists.txt, CMakePresets.json, .gitignore, cmake/MugenAndroid.cmake (novo), android/** (novo), .github/workflows/android.yml (novo), docs/android-port/{README,03-decisoes,LOG}.md
Arquivos que a PRÓXIMA conversa precisa receber: README.md e 03-decisoes.md (docs/android-port), esta entrada do LOG.md, o log do CI Android (`android.yml`) e o relatório do aparelho. Para P2: `src/mugen.h`, `src/game.h`, `src/ftol.h` e a lista de structs com `MUGEN_ASSERT_SIZE` (ver 02-fases.md).

### 2026-11-24 · P0 (atualização)
Decididas D-001 (arm64-v8a nativo) e D-010 (A06 5G; ordem software→GLES→Vulkan). Docs atualizados.

### 2026-11-24 · P0 · conversa 1
Estado da fase: EM ANDAMENTO
Feito: análise do repo (commit cc94cfe) e criação de docs/android-port/ (README, 01, 02, 03, 04).
Pendente: confirmar D-001..D-006; criar branch android/main e commitar estes docs.

### P3b M2 fix: ini.c 64-bit capacity bug
- Device (A065M): "Can't access [Video] / Error reading data/mugen.cfg".
- Cause: `Ini_Parse` sized its line-pointer arrays in bytes assuming 4-byte pointers (0x400 per 256 lines); on arm64 this overflowed the heap once a file passed 256 lines. Now sized as `capacity * sizeof(char *)`.
- Verified on host with ASan (705-line CRLF cfg): old code heap-buffer-overflow at ini.c:282, new code clean, [Video] found.
- Audit of other alloc sites with hard-coded sizes found no other pointer-size cases.
- Next: owner retests "Start engine" and sends report/logcat. Open: first-run silent close (~1 s) not yet explained.

### P3b M2 fix 2: RenderMode forced to System on Android (D-013)
- Device log (A065M, mugen.cfg of 1.1b1): engine passes config/timer/input/sound stubs, then "render mode 2_20, trying 1280x720x32 ... failed". Render mode 2 = OpenGL (original default); SDL_SetVideoMode(SDL_OPENGL) fails (SDL2 on Android has only GLES, GL 1.1/GLEW are stubs) and Video_SetMode does not retry for OpenGL.
- Change (system.c, Android only): any RenderMode other than System is replaced by System, logged as "android: RenderMode N unsupported, using System (D-013)". "failed (<SDL_GetError>)" now logs the SDL error on Android.
- Observed: after the error the engine thread blocks in the message box and does not pump events; the UI thread then times out on focus ("not responding", 10 s). Expected to disappear once the engine reaches its main loop; revisit in M3 (events during long init).
- Next: owner retests "Start engine"; expect to get past video init (next: font/TTF stub, fight.def, motif).

### P3b M2 fix 3: sound decode NULL session, palgroups size, error-exit crash
- Device log (A065M): with System renderer the engine now passes video, fonts, options, system.def and system.spr, then crashes in Snd_DecodeWavResampled (system.snd). Cause: libresample stub (D-003) makes resample_open return NULL, Resampler_Open returns NULL, and the unchecked `session->vtbl` dereference faults. Now the sound is not loaded (status WAV_ERR_UNKNOWN) and the caller continues, as for any undecodable WAV. Expected: no sound until P4.
- Earlier crashes (first-run silent close): Error_Exit -> GameVars_Free -> Match_FreeAssets dereferenced a NULL g->palgroups when the error came before its allocation. Guarded.
- 64-bit: `calloc(1, 0xC)` for PalGroups (16 bytes on arm64) -> sizeof(PalGroups). Audit of other literal allocation sizes in src/: none left.
- Next: owner retests "Start engine" (expect to pass the motif load; next likely fight.def/fonts/select screen).

### P3b M2 fix 4: Lua GC aborted by bionic FORTIFY (false positive)
- Device (A065M, build-id 5a5a30b5): engine loads fight data, then aborts in Lua_Init: logcat "FORTIFY: strchr: prevented read past end of buffer". Symbolized in CI (new informational step, android/tools/symbolize-addrs.txt, build-id compared): abort in lgc.c:167 traversetable (strchr on a weak-table mode string) <- propagatemark <- singlestep <- luaC_step <- lua_pushcclosure <- luaopen_os.
- Cause: Lua 5.1 stores string bytes right after the TString header; FORTIFY sizes the object from the header only. Fix: lua51 is compiled with -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 (cmake/MugenAndroid.cmake). Rest of the engine keeps FORTIFY.
- Next: owner retests "Start engine" (expect Lua init, then game loop / title screen).

### P3b M2 result: engine reaches the title menu on device; screen diagnostics added
- Device (A065M): Lua init OK, "Initialize OK", gameflow loop, "Entering mode select". No crash; the process stays up.
- Visible: black screen, a blinking dark-grey rectangle and a purple bar at the bottom (half width). Looks like menu highlight / simple fills drawn, sprites and fonts (system.sff / .fnt) not. Touch does nothing: no touch->input mapping exists yet (planned, not part of M2).
- Added (Android only, gfx.c Gfx_AndroidDebugFrame): at frames 30/120/400/1200 logs buffer format, masks and non-black sample count, and saves screen-<frame>.bmp in the data directory (next to mugen.log).
- Next: owner sends screen-120.bmp (or 400) and the mugen.log lines "android frame ..." to tell a decode/draw problem (sprites) from a presentation problem (compat blit/flip).

### P3b M2 fix 5: 16-bit depth for the System renderer; watchdog for the touch freeze
- Device frame log (A065M): buffer 1280x720 **32bpp**, only two colours in the buffer (menu highlight, purple bar), 910/57600 non-black samples. Cause: Sprite_DrawSoft (sprite.c) draws only to 16-bit targets (`g_targetBpp != 16 -> return`); Config_Load sets depth=16 for RENDER_SYSTEM and 32 for OpenGL, and mugen.cfg says OpenGL, so the depth was already 32 when System_Init replaced the renderer. The Android override moved into Config_Load (before the depth rules); the one in System_Init stays as a backstop.
- Same log: frames stop after ~120 (right when the owner touched the screen) and the UI thread is reported "not responding, waited 10 s for MotionEvent": a freeze on first touch (SDL2 touch -> compat mouse events), cause unknown. No stack was available, so a diagnostic watchdog (android/app/src/main/cpp/mugen_watchdog.c, tag mugen-wd) was added: no frame for 3 s -> every thread logs state, wait channel and native backtrace (pc relative to libmugen.so).
- SDL_SaveBMP result and cwd are now logged ("android: SDL_SaveBMP screen-N.bmp -> r in <cwd>"); the BMPs were not found by the owner.
- Next: retest. If it freezes again: send the logcat with the mugen-wd lines; I symbolize them in CI (same build-id).

### P3b M2 fix 6: soft keyboard popping up
- Keyboard_SetEventHandler calls SDL_EnableUNICODE(1); sdl12-compat maps it to SDL_StartTextInput, so Android shows the IME at start. Skipped on Android (unicode field stays 0; only the debug console text is affected). Revisit with the touch/gamepad layer (P6).

### P3b M2: menu on device; freeze on touch = lock-order deadlock in sdl12-compat (patched)
- Device (A065M): with the 16-bit System renderer the title menu and the intro render correctly (screenshot OK). Minor purple specks around menu text, in backgrounds and near sprites in the intro (to investigate: transparency/mask colour or 16-bit blend).
- Freeze on first touch, from the mugen-wd dump: UI thread in onNativeTouch -> SDL_PushEvent -> compat filter -> SDL_LockMutex; engine thread in compat SDL_PollEvent -> SDL_PumpEvents -> SDL2 SDL_PollEvent -> SDL_PushEvent -> SDL_LockMutex. Opposite lock order (EventQueueMutex vs SDL2 watcher lock). Fix: patch in third_party/sdl12-compat (D-015 item 9, README-mugen.md item 2).
- BMPs: SDL_SaveBMP never produced files (not needed any more; the screenshot of the owner is enough). Left in; remove in M3.
- Next: owner retests touch. Then the purple specks, then M3 (lifecycle).

### P3b M3 (start): lifecycle
- Owner: touch no longer freezes (APK with the compat lock-order patch). Title menu and intro run.
- Lifecycle in the engine: Events_Poll already turns SDL_ACTIVEEVENT (APPINPUTFOCUS) into g_onActivate (System_OnFocusLost/Gained, window_active, pause_on_defocus, mute/pause of sound). Added (Android only, System_OnFocusGained): Timer_ResetFrame() so the engine does not run every missed frame after SDL2 blocked the pump while the app was paused.
- Removed the BMP code from the frame diagnostic (never wrote files); kept the one-line frame-30 log and the watchdog beat.
- Codec check (host, ASan): RLE8 encode/decode round trip clean (3000 random bitmaps). The RLE5 and LZ5 *encoders* read past their input and misalign stores (encoder-only, not used by the game at load); decoders could not be exercised this way. The purple specks stay open.
- To verify on device: Home -> back to the app (no catch-up burst, menu alive), screen off/on, rotation.

### P3b M3: commits of the previous session (recorded after the fact)
- 571af93 accelerometer is not a joystick (SDL_ACCELEROMETER_AS_JOYSTICK=0 via Os.setenv in MugenActivity.onCreate) and sensorLandscape in the manifest (D-017).
- a7030b6 UiWatchdog.kt (tag mugen-ui): reports who blocks the UI thread (ANR seen on focus changes).
- 1f1768f / b2593f8 mugen_spritediag.c: wraps Sprite_DrawSoft8 (-Wl,--wrap) and logs once per tiny sprite (w<=16, h<=3) with slot, key, size, axis, draw params and first pixels with RGB565 colours. Prefix "spritediag" in mugen.log/logcat.
- CI Android green on all four; Build (Windows) was not dispatched for them: done now.
- Device (owner, A065M): a fight now runs (stage and both fighters render). Small dark dashes (about 8x2 px) remain at fixed places: on the ground 115 px in front of each fighter (symmetric around the screen centre), at points of the title menu background, and in the first screenshot near the feet. They do not exist in the PC build.
- Next: owner sends logcat with the "spritediag" lines from a fight and the title menu to identify the sprite.

### P3b M3: ANR "not responding" repeating during play = SDL assertion dialog on the UI thread (D-018)
- Owner log (mugen-ui watchdog): UI thread WAITING in SDLActivity.messageboxShowMessageBox called from SDLAudioManager.addAudioDevice (Android audio-device callback). Logcat: "SDL/ASSERT ... add_capture_device ... HasCaptureSupport" and an "Assertion Failed" window. SDL2 was built with assertions on; the dialog needs the UI thread, which is the one that raised it.
- Fix: SDL_ASSERTIONS=disabled (SDL2) and SDL_ASSERT_LEVEL=0 (sdl12-compat) in cmake/MugenAndroid.cmake.
- The log had no "spritediag" line: the capture was taken at the title menu, before any tiny sprite was drawn under the diag's thresholds, or the drawing of the dashes does not go through Sprite_DrawSoft8 (to check next). Only "android frame 30" is in it.

### P3b M3: pixel watch to find what draws the dashes
- spritediag found nothing from tiny sprites, so the dashes are not a small sprite through Sprite_DrawSoft8 (or come from another primitive). New diagnostic: on frames 45/150/400 Gfx_AndroidDebugFrame calls Mugen_DiagScanFrame, which scans the finished RGB565 buffer for short (4-12 px) one-colour runs whose left/right neighbours are equal (a "dash") and logs "spritediag: frame N dash at x=.. y=.. len=.. colour .. around ..". The first 6 become watch points.
- From then on wrappers (--wrap) around Sprite_DrawSoft8/Sprite_DrawSoft, Gfx_SoftClear, the Soft rect/line/pixel primitives and BgElem_DrawParallaxSoft[Masked] compare those pixels before/after and log "spritediag: watch i (x,y) old -> new by FUNC args". The last line per frame names the call that leaves the dash. Max 160 watch lines.
- Noted: Gfx_SoftClear keeps the original quirk (indices w*h..1: pixel 0 never cleared, one element written past the end); harmless here but worth a guard if it shows up in ASan later.
- Delete mugen_spritediag.c and the --wrap loop in cmake/MugenAndroid.cmake when the dashes are explained.

### P3b M3: ANR still there (assertions) and the first pixel watch caught dithering
- Owner log from e52a2b9: "SDL/ASSERT add_capture_device ... HasCaptureSupport" and the UI thread in messageboxShowMessageBox again: SDL_ASSERTIONS=disabled was not enough (the Android build does not take SDL_DEFAULT_ASSERT_LEVEL from the CMake variable). Fix: target_compile_definitions(SDL2 PRIVATE SDL_ASSERT_LEVEL=0) in cmake/MugenAndroid.cmake (SDL_assert.h honours SDL_ASSERT_LEVEL first).
- The pixel watch worked (frame/draw order visible: SoftClear -> DrawSoft8) but the dash detector matched the dither of the title background (colours differing by 1-2 LSB at y=4). Detector now requires the run to be clearly darker (luma -20) than its surroundings and the rows above/below to match the surroundings; it scans every 20 frames until it finds dashes, logs the watch for 3 frames, then stops.

### P3b M3: dashes traced to a character sprite; ANR confirmed gone
- Owner (APK with SDL_ASSERT_LEVEL=0 on SDL2): no "SDL/ASSERT" in the log and no "not responding" so far. D-018 effective.
- Pixel watch in a fight (frame 320): two dashes at (329..334,316) and (930..935,376), symmetric around the centre. For both, the LAST write each frame is Sprite_DrawSoft8 of a sprite drawn unscaled (scale 100, blend 0) at the fighters' ground axis (360,660) / (920,660); the dash colour appears with one animation slot (3 or 4) and is absent with another (2). So the pixels are in the decoded sprite data of that frame (or its palette mapping), not drawn by a later primitive.
- Next: DETAIL lines (set/slot/key/format/pal and the source pixels + RGB565 colours around the watched pixel) to see whether the indices are wrong (decoder: RLE8/RLE5/LZ5/PNG) or the palette entries are.

### P3b M3: dash attribution by per-frame draw record
- Owner log (fight, frame 500): dash at (579..582,664), colour 95bd amid b71f. The before/after watch could not name the writer: the dash is transient (pixel was 2ad7 on the next frames), and the writers seen were BgElem_DrawParallaxSoft (2a77) then an add-blend sprite (slot 3, scale 4.00); in the previous run the dash at (332,316) came with slots 3/4 drawn unscaled at (360,660) and vanished with slot 2.
- New approach: every Sprite_DrawSoft8 on the screen buffer is recorded during the frame (ring of 6000); when the end-of-frame scan finds a dash, the last 4 recorded draws covering it are reported (set, slot, key, size, axis, format, palette, scale/flags/blend, source pixel + rows around it, and which palette indices equal the dash colour). Up to 4 scans, >= 60 frames apart. The before/after watch is now inert (no watch points).

### P3b M3: the dash colour is not any palette colour; recorder now covers every writer
- Owner log (draw record, fight + menu): the dash colour changes between frames at the same place (292e, then 41d5 at (930,376); 28a5 elsewhere) and is NOT in the palette of any covering sprite ("palette entries equal ... none"). The covering sprite draws (stage layer slot 0, a 200x420 light sprite, character sprites at scale 4) all have normal source pixels there. So either an additive/subtractive blend produced it, or something that is not a sprite draw wrote it after them. The owner also sees the dashes under the menu option text (title screen background), so it is not specific to characters.
- mugen_spritediag.c rewritten: records every write to the screen buffer as an event with a bounding box (sprites incl. non-paletted, Gfx_Soft rect/line/pixel/clear primitives incl. add/sub/blend/half variants, SDL_UpperBlit/SDL_FillRect onto 16-bit 1000+ px surfaces, both parallax drawers). The dash report lists the last 8 events covering the dash, newest first, with source pixel/palette for sprites. --wrap list in cmake/MugenAndroid.cmake extended to match.

### P3b M3: dashes parked (codecs ruled out); what is known
- Codecs: the engine's Lz5_Decode and Rle8_Decode (spritecodec.c, copied verbatim into a host harness, gcc ASan+UBSan) give bytes IDENTICAL to an independent Python reference on all 281 sprites of the owner's kfm720.sff (279 LZ5, 2 RLE8): no decoder bug, no 32/64-bit issue there. Sprite data (e.g. 0,2) legitimately has bands of palette index 29 etc.
- The dash colours seen in the fight (4249, 31a7, b34a, 28a5, 41d5, 7bf2 "around") are all entries of the SFF's palettes 3/4 (pal3 idx 19/20/28/17): they are the character's own shading pixels drawn with the selected palette, i.e. in a fight my detector (>=4 px dark run, <=3 rows) also flags real dark details of the 4x sprites. The fight "dashes" in the engine buffer are therefore mostly NOT defects. Draws seen at the dash pixels: DrawSoft8 of the character (blend 0) after a blend 1 (shadow) draw at an offset, source idx in the sprite, nothing foreign.
- The title-menu dashes the owner circles (black, ~8x2 px on the textured brushed-metal background) were never found by the detector in the engine buffer: it requires equal left/right neighbours and a flat surround, which a textured background does not give. Open question: are they in the engine buffer (needs a tolerant detector on the menu frames) or introduced after it (sdl12-compat 16->32 conversion / SDL2 texture upload / scaling)? Next steps if resumed: (1) detector by luma contrast only, scanning menu frames, dump a 40x8 crop of the RGB565 buffer; (2) in sdl12-compat, compare the 16-bit source rows with the converted rows for the same pixels; (3) check on the PC build whether menu dashes exist there with the same system.sff.
- Owner decision: leave it for later. Cosmetic, does not block P3b. Diagnostics (mugen_spritediag.c + --wrap list) stay in the tree and must be deleted when this is closed.

### Diagnósticos temporários marcados para remoção
- Novo `docs/android-port/05-diagnosticos-a-remover.md`: tabela com os 7 itens temporários (spritediag + `--wrap`, log do quadro 30, watchdog nativo `mugen-wd`, watchdog de UI `mugen-ui`, simbolização no CI, rótulo "(diag)", relatório do launcher/`mugen-diag`), onde estão, tag de log, motivo e quando remover; e a lista do que NÃO remover (SDL_ASSERT_LEVEL=0, patch de locks, Lua sem FORTIFY, override do renderer, etc.).
- Cada item recebeu o marcador `REMOVER-NO-RELEASE` no código (comentários apenas): `grep -rn "REMOVER-NO-RELEASE" .`. Ligado no README (índice) e no P12 em `02-fases.md` como passo obrigatório antes do release.

### P3b M3: CONCLUÍDO (ciclo de vida verificado no A065M)
- Owner: Home, esperar 5 s e voltar → o jogo continua de onde parou. ANR/diálogo de asserção não voltou (D-018).
- Observação aberta (não bloqueia): depois de MUITO tempo em segundo plano, ao voltar aparece tela preta por alguns segundos e o jogo retoma de onde estava. Provável causa: o Android destrói a superfície/contexto GL enquanto o app está parado e o SDL2/sdl12-compat recria a janela e a textura de apresentação (e o engine só volta a apresentar depois). Investigar no P5/P6 (apresentação via textura GLES própria); medir quanto tempo leva e se há trabalho do engine (carga/Timer_ResetFrame) no intervalo. Teste de tela apagada/acesa e rotação: o dono relatou "passaram" ("os testes passaram").
- Pendências do P3b: traços escuros do menu (estacionado, ver bloco "dashes parked"); remover diagnósticos (P12, `05-diagnosticos-a-remover.md`); PR da `android/p3b-sdl` para `android/main`.
- Combinado com o dono: o CI não é consultado a cada push; só se o resultado for necessário (aí pede-se o log).

### Pendência 4 (desempenho): medidor de fps antes do P5
- Novo `mugen_perf.c` (item 8 de `05-diagnosticos-a-remover.md`): `--wrap` de `SDL_UpdateRect` e `SDL_Flip` (onde o sdl12-compat converte 16→32 bpp na CPU e envia a textura) e, a cada 120 quadros, uma linha `perf:` com fps, período médio do quadro, CPU média da thread da engine por quadro e tempo médio em UpdateRect/Flip. Serve de linha de base para comparar com o P5 (RGB565 direto para textura GLES).
- Como ler: se o período ficar ~16,7 ms (60 fps) com CPU baixa, o limitador de quadros é quem manda e o caminho de apresentação não é gargalo; se o período passar de 16,7 ms e UpdateRect+Flip for grande parte dele, a conversão é o gargalo.
- Aguarda o log do dono (menu ~10 s + luta ~30 s).

### Medição de fps: o log recebido não tem quadros
- Log do dono (perf build): a engine entrou em "Mode select init" (06:36:02.685) e depois não escreveu mais nada: nem "android frame 30" (que nos logs anteriores vinha ~1 s depois) nem linha `perf:`. Sem crash/tombstone e sem `mugen-wd`, porque o watchdog só era armado no primeiro quadro apresentado. Ou seja: nenhum quadro foi apresentado nessa execução (travada antes do 1º present, possivelmente intermitente) — não dá para medir fps com ela. Não se sabe ainda se o `--wrap` de SDL_UpdateRect/SDL_Flip tem relação (a build anterior, sem ele, passou).
- Mudança: `sdlmain.c` (ramo Android) chama `Mugen_WatchdogBeat()` antes de `Mugen_EngineMain`, armando o watchdog logo no início; se travar antes do 1º quadro, o `mugen-wd` despeja as threads em 3 s.
- Próximo: o dono repete a medição e conta o que viu na tela; se travar de novo, o log traz o despejo.

### Medição de fps (A065M, build 1f6e999) e novo indício dos traços
- **Perf (menu/intro/demo, sem toque):** 20–34 fps (alvo 60). Período do quadro 29–49 ms; CPU da thread da engine ≈ o período (27–47 ms, ~95% ocupada); `SDL_UpdateRect` (conversão 16→32 bpp + envio da textura no sdl12-compat) ≈ 11,3–11,9 ms por quadro, constante; `SDL_Flip` 0 (a engine só chama UpdateRect). Em três fases por volta de 30 fps (cpu ~27–30 ms) e numa fase mais pesada ~21 fps (cpu ~45 ms). Conclusão: o caminho de apresentação custa ~12 ms (~35–40% do quadro nas fases leves) e o resto (~15–35 ms) é o renderizador por software da própria engine em 1280x720 (4x os pixels do original). P5 sozinho (RGB565 direto para a textura) leva as fases leves a ~55–60 fps mas não as pesadas; será preciso também otimizar o desenho por software (NEON/loops, menos conversões) ou reduzir a resolução interna. Ver P5.
- **Traços do menu estão no buffer da engine** (o detector novo, que aceita fundo texturizado, achou 6 em 6 varreduras do menu): runs de 4 px na cor 0000 (preto) sobre o fundo ce9b/d6dc; o par (406,89)+(1206,89) e (287,290)+(1087,290) difere exatamente 800 px = a largura do sprite de fundo ladrilhado, e o ponto anda ~118 px por 60 quadros (fundo rolando) ⇒ o preto vem de pixels do próprio sprite de fundo (índice 0 = transparente sobre o buffer limpo em preto, ou cor preta) e não de pós-processamento. O relatório de causa estava poluído pelos eventos "DrawSoft(any sprite)" (caixa total) que ocupavam os 8 lugares; corrigido (agora só caixas reais, 10 lugares, presente excluído). Hipótese principal: o fundo do título deveria ser desenhado OPACO (BgElem mask=0 por padrão: Sprite_DrawSoft8 usa a variante opaca, índice 0 desenhado), e no Android algum campo (mask/flags) chega diferente; ou a camada de baixo não é desenhada. Próximo log mostrará o sprite, índice e flags do desenho que cobre o ponto.

### Traços nas lutas = detalhe real do sprite (resolvido como falso positivo); menu continua aberto
- Log f87b3dee (demo de luta, frame 320): traço de 6 px, cor 41d5 em volta de 83fa. O desenho que escreve ali é o personagem (slot 4, key 0,2, flags 100f, P2 virado). Mapeando o ponto com o espelhamento (o relatório usou o mapeamento sem espelho para esse evento), a fonte tem, nas linhas 130–136, uma faixa diagonal de índice 19 entre índices 17: na paleta 4 do kfm720.sff pal4[19]=41d5 e pal4[17]=83fa — exatamente as cores vistas. Ou seja, é sombreamento do próprio sprite 4x (dobra do gi), que o detector marca como "traço" por ter 6 px e ser mais escuro que o entorno. NÃO é defeito do render. O mesmo vale para as outras cores de "traço" de lutas (pal3 idx 19/20/28, pal4 ...).
- Restam só os traços PRETOS (0000) do fundo do menu (log e1e55d69). O detector agora só aceita runs de cor 0000 sobre área clara, para não gastar as 4 varreduras com sprites de luta; o relatório lista os sprites que cobrem o ponto (com índice e flags). Limitação conhecida do relatório: não aplica o espelhamento/flip vertical (eventos blend 1 de sombra/reflexo aparecem como cobrindo sem cobrir de verdade).

### Decisão do dono: traços do menu ficam para quando houver controles (P10)
- O dono pediu para NÃO continuar investigando os traços agora. Retomar só quando houver entrada por toque (P10) e for possível navegar menus/lutas. O que já se sabe está nos blocos acima (traços de luta = sombreamento do sprite, não é defeito; traços pretos do menu = pixels do fundo, detector de runs 0000 em `mugen_spritediag.c`, relatório lista o sprite/índice/flags). Quando retomar: rodar 30 s no menu e mandar o log `spritediag`.
- Desempenho: a MEDIÇÃO está concluída (baseline 20–34 fps no menu/intro/demo; UpdateRect ~11,7 ms/quadro). A OTIMIZAÇÃO (RGB565 direto para textura GLES + acelerar o desenho por software) é a fase P5 e ainda não foi feita; remedir com lutas reais quando houver controles.
- Próximo passo escolhido pelo dono: áudio real (P4 / D-003).
