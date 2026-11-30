# Melhorias futuras (depois que o projeto estiver finalizado)

> Itens opcionais, fora do escopo das fases P0–P12. Só retomar quando o port estiver fechado (release feito). Cada item diz
> de onde veio e o que precisaria ser feito.

| # | Melhoria | Origem | O que fazer |
|---|----------|--------|-------------|
| 1 | **Foco de áudio em ligação / outro app** | P4d, D-037 | O SDL2 não pede foco de áudio ao Android; numa ligação o sistema silencia ou abaixa o app, mas o jogo não sabe e não pausa a música. Implementar no lado Kotlin (`AudioManager` + `AudioFocusRequest`): ao perder o foco, pausar o BGM/SFX (mesmo caminho do `System_OnFocusLost`); ao ganhar de volta, retomar. Tratar também `ACTION_AUDIO_BECOMING_NOISY` (fone desconectado) pausando. Atenção à regra de não mexer no overlay de toque: fazer em classe própria. |
| 2 | MIDI / MOD no Android | P4d, D-037 | O SDL_mixer vendorizado não inclui timidity/fluidsynth/mikmod. MOD com libmikmod é o mais barato; MIDI exigiria um sintetizador por software (TinySoundFont ou timidity) e um banco de sons. |
