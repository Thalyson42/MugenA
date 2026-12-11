# Diagnósticos temporários — fora do release (P12, D-064)

> **P12 (D-064): nada aqui precisa ser apagado.** Todos os itens (1 a 5, 8 a 10) só existem no APK de diagnóstico (`MUGEN_ANDROID_DIAG`, `-PmugenDiag=1`,
> workflow manual `android-diag.yml`); o APK de release não os tem (um passo do `android.yml` confere). Ficam no código, desligados, para o QA em outros
> aparelhos. Exceções que ficam nos dois builds: as sondas de tempo do sdl12-compat (parte do item 8, custo desprezível) e a classe `MainActivity`
> (item 7), sem botão no release. O item 6 (nome) virou `${appLabel}`. O texto abaixo é o histórico de como remover de vez, se um dia for preciso.

> Tudo aqui foi colocado só para investigar problemas no aparelho de referência (SM-A065M). **Nenhum muda o comportamento
> do jogo**, mas custam tempo/log e não devem ir para o APK de release. Cada item está marcado no código com o texto
> **`REMOVER-NO-RELEASE`**. Para achar todos: `grep -rn "REMOVER-NO-RELEASE" .` (e conferir que não sobra nada com
> `grep -rniE "spritediag|mugen-wd|mugen-ui|Mugen_Diag|Mugen_WatchdogBeat" --include=*.c --include=*.kt --include=*.cmake --include=*.yml .`).
> Quando um item for removido, risque-o aqui e registre no `LOG.md`.

| # | Item | Onde | Tag no log | Para que serviu | Remover quando |
|---|------|------|-----------|-----------------|----------------|
| 1 | Gravador de escritas + detector de "traços" | `android/app/src/main/cpp/mugen_spritediag.c`; fonte na lista de `cmake/MugenAndroid.cmake`; laço `foreach(_w ... --wrap=...)` no mesmo arquivo (também `SDL_UpperBlit`/`SDL_FillRect`); chamadas `Mugen_DiagWantScan`/`Mugen_DiagScanFrame` em `Gfx_AndroidDebugFrame` (`src/gfx.c`) | `spritediag` | achar quem desenha os traços escuros (~8x2 px) do menu/lutas | causa dos traços achada **ou** decidido que não vale mais a pena (ver `LOG.md`, "dashes parked") |
| 2 | Log de quadro 30 da tela composta | `Gfx_AndroidDebugFrame` em `src/gfx.c` (bloco `#if defined(MUGEN_PLATFORM_ANDROID)`) | `android frame` | distinguir tela preta de problema de apresentação | junto com o item 3 (ele também chama o beat do watchdog) |
| 3 | Watchdog nativo de travamento | `android/app/src/main/cpp/mugen_watchdog.c` (+ lista de fontes no CMake); declaração e chamada `Mugen_WatchdogBeat` em `src/gfx.c` | `mugen-wd` | despejar a pilha de todas as threads quando a engine para de apresentar quadros (achou o deadlock do toque e o abort do Lua) | fim do P3b/M3 com boot estável (ou P12 no mais tardar) |
| 4 | Watchdog da thread de UI | `android/app/src/main/java/io/github/thalyson42/mugen/UiWatchdog.kt` e a chamada `UiWatchdog.start()` em `MugenActivity.kt` | `mugen-ui` | mostrar quem bloqueia a thread principal (achou o diálogo de asserção do SDL2 = ANR) | junto com o item 3 |
| 5 | Simbolização de endereços de crash no CI | passo "Symbolize device crash addresses" e o passo `nm` anterior em `.github/workflows/android.yml`; arquivo `android/tools/symbolize-addrs.txt` | (saída do CI) | transformar `pc` de tombstone em função/linha | quando não houver mais crash nativo para investigar |
| 6 | Nome "MUGEN (diag)" do app | `android:label` em `android/app/src/main/AndroidManifest.xml` | — | distinguir o APK de diagnóstico | P11 (app shell) / release: nome final |
| 9 | Log de `TTF_OpenFont` | `android/app/src/main/cpp/mugen_ttfdiag.c` e, em `cmake/MugenAndroid.cmake`, o `target_sources` e `-Wl,--wrap=TTF_OpenFont` (bloco `MUGEN_TEXT_REAL`) | `ttfdiag` | explicar no logcat por que uma fonte TrueType não abre | depois que o texto TrueType for confirmado no aparelho (ou P12) |
| 8 | Medidor de desempenho (fps, CPU, e a partir do P5 as categorias exclusivas de tempo por tick: `perf2:`) | `android/app/src/main/cpp/mugen_perf.c` (lista de fontes e `--wrap=SDL_UpdateRect`/`SDL_Flip`/`Timer_WaitFrame`/`Timer_ResetFrame` no CMake); chamada `Mugen_PerfFrame` em `Gfx_AndroidDebugFrame` (`src/gfx.c`); `src/platform/perf_hooks.h`; marcas `PERF_MARK/PERF_TICK` em `src/gameloop.c`; `PERF_DIAG/PERF_CALL` e a sonda por classe (`Mugen_PerfSpriteDone`, D-038) nos wrappers de `mugen_spritediag.c`; sondas `Mugen_CompatProbe`/`Mugen_CompatCount`/`Mugen_CompatNeonState`/`Mugen_CompatBench` em `third_party/sdl12-compat/src/SDL12_compat.c` (D-032) | `perf`, `perf2`, `perf3`, `perf3b`, `perf4`, `perf5`, `perf6`, `mugenperf` (+ arquivo `perf.txt` na pasta de dados) | medir fps, CPU da thread da engine e tempo de `SDL_UpdateRect`/`SDL_Flip` (conversão 16→32 bpp do compat) antes e depois do P5 | depois que o P5 comparar antes/depois (ou P12) |
| 7 | Relatório de diagnóstico do launcher e `mugen-diag` | `MainActivity.kt` (tela com relatório, cópia para a área de transferência, `GL_EXTENSIONS`) | `mugen-diag` | verificar GL/Vulkan e a sonda SDL no aparelho | P11: decidir o que vira tela "Sobre/Diagnóstico" do usuário e o que sai |
| 10 | `[Video] VulkanDebugFail` (1 = a sonda do Vulkan falha; 2 = o init falha com janela e dispositivo já criados) | `g_vulkanDebugFail` em `src/render/renderer_vulkan.c`; leitura em `src/config.c`; usos em `src/system.c` e `src/render/vk_gpu.inc` | `vulkan: ... forced` | testar no aparelho os dois caminhos de fallback para o GLES (P8 V8.5) | P12 (release); fica até lá para repetir o teste do fallback se o código de vídeo mudar (fallback verificado no P8 V8.5) |

## NÃO remover (parecem diagnóstico, mas são correções)
- `SDL_ASSERT_LEVEL=0` no SDL2 e no sdl12-compat (`cmake/MugenAndroid.cmake`, D-018): sem isso o diálogo "Assertion Failed" trava a UI (ANR).
- Patch de ordem de locks no `sdl12-compat` (D-015 item 9): evita o deadlock do toque.
- Lua sem `_FORTIFY_SOURCE` (`cmake/MugenAndroid.cmake`): falso positivo do bionic.
- Override de `RenderMode` para System e profundidade 16 (D-013), `Timer_ResetFrame` em `System_OnFocusGained`, `SDL_ACCELEROMETER_AS_JOYSTICK=0`, `sensorLandscape`, `SDL_EnableUNICODE` pulado no Android (D-017).
- Os `Log_Printf("android: ...")` de decisões de configuração (poucos, informativos).

## Como remover (resumo)
1. Itens 1–3: apagar `mugen_spritediag.c` e `mugen_watchdog.c`, tirar os dois do `target_sources`, apagar o `foreach(--wrap)` no CMake,
   apagar `Gfx_AndroidDebugFrame` e a chamada em `Gfx_Present` (`src/gfx.c`). Compilar Android **e** rodar `Build` (Windows).
2. Item 4: apagar `UiWatchdog.kt` e a linha em `MugenActivity.kt`.
3. Item 5: apagar os dois passos do workflow e `android/tools/`.
4. Item 8: apagar `mugen_perf.c`, `src/platform/perf_hooks.h`, a chamada em `gfx.c`, as três marcas em `gameloop.c`, os macros `PERF_DIAG/PERF_CALL` (se `mugen_spritediag.c` ainda existir) e os nomes `SDL_UpdateRect SDL_Flip Timer_WaitFrame Timer_ResetFrame` do `--wrap`. Itens 6–7: no P11.
5. Conferir com os `grep` do topo; rodar um boot no aparelho (menu → luta → Home → voltar) para ver que nada dependia deles.
| 10 | Posições iniciais do Simul expandido | `Round_PlacePlayers` em `src/matchload.c` (bloco `REMOVER-NO-RELEASE`) | `simul-pos:` (em `mugen.log`/logcat `mugen`) | ver as posições reais de P1..P8 por stage (P16) | P16 aprovado no aparelho |
