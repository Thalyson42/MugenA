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

## P17 — pausa e atalhos de debug (aparelho)
1. Em luta, toque no botão **II** (ao lado do ESC): o jogo congela e abre o menu de pausa. **Continuar** retoma. O status do menu mostra "jogo pausado" / "jogo rodando".
2. Com o controle (R3, ou o botão escolhido em Controles): abre o mesmo menu; direcional move o foco, A aperta, B continua; durante o menu nada chega ao jogo.
3. Fora de luta (menus, seleção): o botão só mostra "A pausa só funciona durante a luta".
4. Menu **+1 quadro** com o jogo pausado: avança exatamente 1 quadro por toque.
5. Sem "Permitir as teclas de debug": os atalhos do console ficam esmaecidos e avisam; Ctrl+I (forçar em pé), F12 e Pause funcionam. Com a chave ligada: **F1/F2** (vida do P2), **Ctrl+F1/F2** (P1), **F3** (poder), **F4** (reiniciar a rodada), **Shift+F4** (partida), **F5** (tempo = 1), **Ctrl+C** (caixas de colisão), **Ctrl+L** (barras), **Ctrl+D** (info de debug), **Ctrl+S/F/V** (acelerar / pular quadros / sincronia), **Ctrl+T** (treino), **Ctrl+1..4** (IA), **Ctrl+Alt+1..4** (jogador), **Ctrl+`** (console).
6. Tela Controles > Botões extras > tipo "Atalho de debug": o botão aparece no jogo e dispara o atalho uma vez por toque; arrastar no editor de layout (segurar o botão redondo) funciona.
7. Desligar "A pausa abre o menu": o botão pausa e continua direto. Desligar o botão de pausa: ele some.
8. Rodar o jogo com e sem a chave: com ela desligada o comportamento é o de antes (o `mugen.cfg` manda).


## P18 — pause dentro do motor (aparelho)
1. Luta Arcade/Versus: botão **II** (ou Pause do teclado, R3 no controle): o jogo congela e o MENU DO MUGEN aparece (nenhuma tela do Android cobre o jogo) com Resume / Character Select / Main Menu.
2. **Resume** e o botão II de novo continuam a luta. Esc/Back também continua (não sai da luta).
3. **Character Select** → janela "Leave the fight?" com No (padrão) / Yes. No volta ao menu; Esc volta ao menu; Yes vai à seleção de personagens.
4. **Main Menu** → mesma janela; Yes vai ao menu principal (sem repetir a intro).
5. Repetir 1–4 com toque, com controle e com teclado; em Arcade, Survival, Team Turns, Simul e Watch.
6. **Training**: pause mostra o menu do training com a nova linha **Debug** no fim; A/B nela abre a janela de debug; esquerda/direita muda de página; A/B executa o item; Esc volta ao training.
7. Na janela: Restore life, P1/P2 life, Max power, Restart round, Restart match, Collision boxes, Debug info, Speed up, Frame skip, VSync, Frame step, AI/players funcionam **sem** AllowDebugKeys no mugen.cfg.
8. Fora da janela de debug, as teclas de debug continuam exigindo AllowDebugKeys (ou a chave do app).
9. Demo e quick VS: Pause mostra só a caixa "PAUSED" de antes.
10. A caixa fica legível e centralizada no motif Espelho (16:9) e nos motifs clássicos.
