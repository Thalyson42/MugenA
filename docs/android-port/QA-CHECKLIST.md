# Checklist de teste (QA) do MugenA

Para testar em outro aparelho (ou no seu, depois de uma versão nova). Use o **APK de diagnóstico**
(pré-release `android-diag`), que instala ao lado do app normal, e mande o relatório no fim.
Aparelho de referência: Samsung SM-A065M (Mali-G52 MC2). Matriz de aparelhos testados: só o A065M até agora.

## Antes
1. Instale `MugenA-diag-*.apk` (nome do app: **MugenA (diag)**).
2. Tenha uma cópia do M.U.G.E.N 1.1 Beta 1 na memória do aparelho (pasta `mugen`, com `data`, `chars`, `stages`, `sound`, `font`).
3. Abra o app, **Escolher pasta do M.U.G.E.N**, conceda o acesso aos arquivos.

## Testes (marque o resultado de cada um: OK / falhou / não testei)
Repita 1 a 7 para cada renderizador em **Vídeo**: Software (System), GLES, Vulkan.

1. **Abre:** **Jogar** chega ao menu do M.U.G.E.N sem fechar.
2. **Luta:** Versus (ou Arcade) com dois personagens, um cenário 2D, 2 rounds completos.
3. **Fluidez:** a luta roda sem engasgos (anote o fps percebido; com o medidor, o `perf2:` do relatório mostra os números).
4. **Som:** efeitos e música tocam; a música em loop reinicia sem estalo.
5. **Toque:** direcional e botões respondem; **Controles** muda o tamanho e o layout.
6. **Controle Bluetooth (se tiver):** conectar com o jogo aberto, desconectar, conectar de novo.
7. **Segundo plano:** apertar Home no meio da luta e voltar (o jogo para e retoma sem correr quadros); apagar a tela e voltar.
8. **Resolução:** em **Vídeo**, 960x540 e 1600x900: o jogo abre e a imagem fica nítida/esticada.
9. **Reabrir:** fechar o app pelo "recentes" e abrir de novo: entra direto no jogo.
10. **Sobre:** mostra a versão e as licenças.

## Mandar o relatório
1. No app (diag), toque em **Diagnóstico**.
2. **Compartilhar relatório de teste** (manda o texto por onde você quiser) ou **Salvar relatório na pasta do jogo**
   (gera `mugen-report.txt`; mande esse arquivo junto com o `mugen.log` da mesma pasta).
3. Preencha no fim do relatório a linha "o que você fez" e abra um *issue* no repositório com o relatório e os resultados acima.
   Se o jogo travou ou fechou, mande também o `adb logcat` da hora, se conseguir.
