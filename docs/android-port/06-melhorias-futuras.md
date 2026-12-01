# Melhorias futuras (depois que o projeto estiver finalizado)

> Itens opcionais, fora do escopo das fases P0–P12. Só retomar quando o port estiver fechado (release feito). Cada item diz
> de onde veio e o que precisaria ser feito.

| # | Melhoria | Origem | O que fazer |
|---|----------|--------|-------------|
| 1 | **Foco de áudio em ligação / outro app** | P4d, D-037 | O SDL2 não pede foco de áudio ao Android; numa ligação o sistema silencia ou abaixa o app, mas o jogo não sabe e não pausa a música. Implementar no lado Kotlin (`AudioManager` + `AudioFocusRequest`): ao perder o foco, pausar o BGM/SFX (mesmo caminho do `System_OnFocusLost`); ao ganhar de volta, retomar. Tratar também `ACTION_AUDIO_BECOMING_NOISY` (fone desconectado) pausando. Atenção à regra de não mexer no overlay de toque: fazer em classe própria. |
| 2 | MIDI / MOD no Android | P4d, D-037 | O SDL_mixer vendorizado não inclui timidity/fluidsynth/mikmod. MOD com libmikmod é o mais barato; MIDI exigiria um sintetizador por software (TinySoundFont ou timidity) e um banco de sons. |
| 3 | **Mais botões no overlay de toque** | P10, D-040 | Hoje há só A B C X Y Z, Start e Esc. Permitir acrescentar botões extras ao layout (adicionar/remover/mover/redimensionar na edição) e salvar em `InputPrefs`. |
| 4 | **Botão de macro (vários comandos num toque)** | P10, D-040 | Botão configurável que injeta duas ou mais ações ao mesmo tempo (ex.: A+B num só botão). Basta o `KeyInjector` (contagem de referências) segurar várias teclas; falta a UI para escolher as ações de cada botão. |
| 5 | **Atalhos de debug do M.U.G.E.N no overlay** | P10, D-040 | Botões/menu opcionais para as teclas de debug do motor (ex.: modo debug, câmera, recarregar, etc.), escondidos por padrão e só ativados por opção. Levantar a lista em `src/` antes (teclas de debug do original) e mapear para teclas injetadas. |
| 6 | **Configurar o gamepad pelas opções do jogo** | P10, D-040 | A tela de joystick do motor está desativada/inutilizável no Android (o gamepad é traduzido em teclado em Kotlin, o `Pads_Init` do motor não é usado). Hoje o remapeamento é na tela "Controles (P10)". Para ter na tela do próprio jogo: ou reativar a tela do motor ligada ao mapeamento do `InputPrefs`, ou expor o mapeamento do Kotlin dentro das opções do motor via JNI. |
