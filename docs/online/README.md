# Online com rollback

Atualize todos os aparelhos para a mesma versão. Em **Host Match**, escolha o modo, o tamanho das equipes, o limite de aparelhos em **Player Limit** e o formato de tela. Use cima e baixo para navegar, esquerda e direita para alterar e **A** para criar. O host abre a seleção com **Start Match**. Nos modos em equipe, a dificuldade, Team.LoseOnKO e Team.1VS2Life vêm do host e valem também nas revanches. Cada aparelho recupera seus valores locais ao sair da luta. As demais regras e os arquivos da partida continuam sujeitos à verificação de compatibilidade.

Em **Online → Player Name**, use o teclado do Android para salvar um nome no aparelho. Use até 16 caracteres, com letras de A a Z, números, espaços, pontos ou hífens.

Todos entram na lista **In Lobby**. Navegue pelo direcional ou por **C/Z**. Use **Join Team** para escolher um lado e **Switch** para trocar quando houver vaga. Abra **In Lobby** com **A**, percorra os nomes com cima e baixo e escolha **Join Lobby** para sair do time sem desconectar. **B** fecha a lista. Fora dela, **B** sai do time ou pede confirmação para sair da sala se você estiver sem time. Só o host pode selecionar um jogador da lista ou uma linha com **X** no time e confirmar a remoção com **Yes**.

Todos podem navegar pelos blocos da sala. Para editar, o host abre **Mode**, **Screen Format**, **Delay** ou **Players** com **A**, escolhe com esquerda e direita e confirma com **A** ou cancela com **B**. O delay pode ser automático ou fixo de 0 a 8 quadros. Mudar o modo limpa os times e mantém todos conectados. O limite de aparelhos pode variar entre dois e a capacidade do modo, respeitando o número de pessoas já na sala. O código permanece o mesmo.

O host usa **Add Bot** para preencher os espaços de lutadores. Os bots não consomem vagas de conexão. Em Turns, as posições posteriores podem ficar livres. No cooperativo, o segundo time é automático. Quando todos estiverem em times e as posições obrigatórias estiverem preenchidas, o host pode iniciar mesmo que sobrem vagas de conexão.

- **VS Mode** — 1v1.
- **Team VS** — escolha Simul ou Turns de 2 a 4 por lado. O limite de aparelhos é o total de lutadores, até oito. P1, P3, P5 e P7 enfrentam P2, P4, P6 e P8. Cada pessoa escolhe seu lutador. Os aparelhos dividem a escolha dos lutadores extras. A CPU controla os bots. Em Turns o controle passa ao dono do próximo lutador e volta ao primeiro jogador do lado nas vagas restantes.
- **Team Co-op** — 2v2, 3v3 ou 4v4. O sorteio usa os grupos de `order` e os limites de `team.maxmatches` do `select.def`. Sem limites positivos, usa todos os grupos válidos. Se faltar um integrante, o sorteio repete alguém do mesmo grupo. Configure o chefe no último grupo para enfrentá-lo no final.
- **Survival Co-op** — 2v2, 3v3 ou 4v4. Cada vitória em round único leva a uma nova equipe sorteada. Cada aliado recupera 20% da vida máxima, até o limite de 100%. Um aliado nocauteado volta com 20% se o time vencer.

Nas campanhas, conecte de dois a quatro aparelhos, até o tamanho da equipe aliada. Usem o mesmo elenco e os mesmos cenários em todos os celulares. A ordem da grade pode variar. Escolham seus personagens e os aliados da CPU. O motor sorteia os adversários. No Team Co-op e no Survival Co-op, a luta começa após todos confirmarem seus personagens e cores. A cada luta, o jogo dá prioridade ao cenário cadastrado para o último adversário da equipe e consulta os anteriores se precisar. Se nenhum tiver cenário válido, todos os aparelhos fazem o mesmo sorteio a partir da lista de cenários. Cada lutador tem sua própria barra de energia em Simul.

No Team Co-op e no Survival Co-op, o KO só derrota o time quando todos os membros caírem, incluindo aliados controlados pela CPU. Entre vitórias, a equipe segue automaticamente para o próximo adversário. Ao perder ou concluir a campanha, o menu oferece **Continue**, **Return to Lobby** e **Main Menu**. Com **Continue** de todos, o Team Co-op repete o adversário após uma derrota. O Survival Co-op e o Arcade concluído começam uma nova campanha com os mesmos aliados. Os aparelhos conferem a equipe adversária, o cenário, o progresso e a vida antes de avançar.

## Estado desta etapa

| Parte | Estado |
|---|---|
| Nucleo de rollback (`src/rollback.[ch]`) | Implementado e testado em host |
| Sessao online: handshake, compatibilidade, comandos por quadro, checkpoints, ping, desconexao (`src/netplay.[ch]`) | Implementado e testado em host |
| Transporte UDP para LAN (`src/net_udp.c`): "Create LAN Match" / "Join by IP" | Implementado e testado em host (loopback real) |
| Adaptador do estado real (`src/online_state.[ch]`): salvar/restaurar/hash de GameVars (faixas da luta), todos os slots de `Player` (principais e helpers), animacao, alvos, projeteis e explods | Implementado, testado em host sobre as estruturas reais (`tests/simul/test_online_state.c`) e ligado ao loop da luta (`gameloop.c`, `round.c`). Inclui rastros ativos, máscaras de tela e PalFX global. Mantém recursos privados dos explods e isola a fila de comandos locais. |
| Hashes de conteudo (`online_menu.c`): personagem (def, cmd, cns, st*, anim; sem paleta), cenario (.def), compartilhado (`data/common1.cns`), regras | Implementado. A seleção de lutadores foi validada em aparelhos. A votação de cenário aguarda teste em aparelhos. |
| Campo de visão online | O host escolhe 4:3, 16:9 ou 19.5:9 antes de criar a sala. A câmera usa o mesmo formato em todos os aparelhos. |
| Lobby LAN (`src/online_menu.c`) | Espelho com fundo animado, endereço local, editor de IPv4 por controle e tela de espera. Outros motifs usam a apresentação em texto. |
| EOS (Connect, Lobbies, P2P) | Opcional, Android arm64. Login por Device ID, salas públicas com lista, código e P2P. Teste nos aparelhos pendente. |
| Build Android | Os fontes online entram no `libmugen.so` (`mugen_core`); compilação nativa ARM64 validada localmente. |

### Como usar a tela Online (LAN)

1. No Espelho atualizado, selecione **Online** entre **Watch** e **Options**. Watch continua abrindo a seleção para assistir à luta. Em outros motifs, adicione `menu.itemname.online = "Online"` em `[Title Info]` para exibir a opção. Se você renomeou Watch na versão anterior, restaure `menu.itemname.watch = "Watch"`.
2. Opcional, arquivo `online.cfg` na pasta do jogo (iguais nos dois aparelhos, exceto `ip`):
   ```
   ip = 192.168.0.10      ; so o convidado: IP Wi-Fi do anfitriao
   port = 7777
   stage = kfm
   rounds = 2
   ```
   O valor de `stage` do anfitrião ou, na ausência dele, `StartStage`, sugere a posição inicial do cursor. Se o cenário não constar da lista, o cursor começa em **Random**. As entradas antigas `p1` e `p2` são ignoradas.
3. Conecte todos os aparelhos à mesma rede local. P1 cria a sala em **Local Network → Host Match** e informa aos convidados o IP e a porta mostrados. Se aparecer **Check WiFi IP** ou houver várias interfaces, confira o IPv4 da rede usada nas configurações do aparelho.
   Cada convidado escolhe **Join by IP**. O editor começa com o IP de `online.cfg` se for válido. Digite o endereço no teclado. **Z** reabre o teclado e o direcional permite ajustar os números. **A** conecta e **B** volta. O último IP usado fica disponível nas tentativas dentro do lobby, sem gravar no arquivo. Sem configuração, ambos usam a porta UDP 7777.
4. Repita a escolha de personagem e cor até completar a escalação. Cada aparelho controla seu próprio cursor. Use **A** para escolher o personagem, **esquerda/direita** para visualizar as cores e **A** novamente para confirmar. Nos modos com votação de cenário, enquanto o outro jogador ainda escolhe, **B** desfaz a confirmação e volta à grade. Nos modos co-op, confirmar a última cor finaliza a equipe. A partir daí, **B** abre a confirmação de saída. Com mais de 64 personagens, **C/Z** mudam apenas a sua página.
   A ordem do `select.def` pode variar. Os personagens escolhidos precisam existir em todos os elencos, com os mesmos caminhos relativos e arquivos compatíveis. A tela exibe as escolhas recebidas. O anfitrião define o número de rounds.
5. Em modos com votação de cenário, depois de confirmar as duas equipes, cada jogador usa **esquerda/direita** para escolher um cenário e **A** para votar. Antes de votar, **B** volta à escolha de cor. O voto é definitivo. **Random** sorteia um cenário local ao confirmar. Votos iguais escolhem esse cenário. Quando os votos diferem, a semente da partida escolhe um dos votos com pesos iguais. A tela VS do Espelho mostra o vencedor.
   A votação usa os arquivos DEF registrados no `select.def` em `stages/` com caminho relativo de até 63 bytes incluindo a extensão. O vencedor deve existir em todas as listas e ter arquivos compatíveis, incluindo o SFF. Se falhar, volte com **B** e confira os arquivos.
6. Após VS e Team VS, use cima e baixo para escolher **Rematch**, **Character Select**, **Return to Lobby** ou **Main Menu**, e **A** para confirmar. O host aguarda todas as escolhas para revanche ou nova seleção. Um voto em **Character Select** abre a seleção para todos, com os personagens anteriores preenchidos. Quem pediu a troca escolhe seu personagem e os demais podem usar **B** para trocar o deles. **Return to Lobby**, **Main Menu** e a perda de conexão de um convidado devolvem os demais à sala. **Main Menu** volta ao título no aparelho que escolheu essa opção. Se for o host, o jogo mantém a sala aberta e ele pode retomá-la ao entrar no Online. Durante a seleção, cada combinação de personagem e cor fica reservada para um único lutador, incluindo bots.

O Android usa as permissões `INTERNET` e `ACCESS_NETWORK_STATE` declaradas no `AndroidManifest.xml`.

### Direct IPv4

No roteador do host, encaminhe a porta UDP escolhida para o IP local do celular. Em **Direct IPv4 → Host Match**, pressione **A** em **UDP Port** para digitar ou ajuste com esquerda e direita. Compartilhe o IPv4 público e a porta. Em **Join by IP**, avance à direita do quarto número para editar a porta. O teclado abre depois do endereço. **Z** reabre o campo selecionado. O padrão é 7777.

Esse caminho exige IPv4 público acessível e pode falhar com CGNAT. O UDP direto aceita convidados sem autenticação e sem criptografia. Remova o encaminhamento ao terminar. O EOS oferece a alternativa com retransmissão.

### Salas com três a oito aparelhos

O host recebe os comandos de cada aparelho e repassa os quadros completos aos convidados. Cada participante mantém previsões, histórico e confirmações por jogador. O host repete até 24 quadros por pacote a partir da confirmação de cada convidado. Durante a luta, **Pause** abre **Resume** e **Quit** enquanto a simulação continua. **Quit** encerra a sessão e volta ao menu Online no aparelho que escolheu sair. Em caso de interrupção temporária, aguarde a retomada ou use **Pause → Quit** durante **WAITING**.

Em grupo, o host é a referência. Ele compara o hash de cada convidado com o seu a cada checkpoint. Se um convidado diverge, o host recupera só esse aparelho, um de cada vez: os dois restauram o último checkpoint que coincidiu e repetem os comandos confirmados até o quadro divergente. Se os hashes continuam diferentes, o host envia o estado desse quadro em pacotes de até 512 bytes e o convidado confere o hash antes de continuar. Os demais convidados continuam enviando comandos e esperam no horizonte da previsão. O host e o aparelho recuperado mostram **RESYNCING**. Como em duas pessoas, cada etapa tem até dois segundos. Se faltar histórico, o hash final divergir, o prazo expirar ou o primeiro checkpoint ainda não tiver coincidido, a partida termina em **DESYNC**. Os testes de falhas pelo painel de diagnóstico continuam específicos das salas de dois aparelhos. A rota pelo host pode aumentar a latência entre convidados.

## Testes

```
cmake -S tests/rollback -B build/rollback-tests -G Ninja
cmake --build build/rollback-tests
ctest --test-dir build/rollback-tests --output-on-failure
```

`ctest` em `tests/simul` tambem roda `online_state_tests`: um mini-combate sobre `GameVars`/`Player`/`KeyedArray`/`Projectile` reais passando pelo rollback (atraso de 1 a 5 ticks) sem divergir e com restauracao exata (inclusive array que cresceu e ponteiros internos de projeteis). Também cobre o resync estrutural: um helper que só o host tem é criado, um que só o aparelho local tem é removido, e um manifesto inválido é recusado antes de qualquer mudança (com `Helper_Create`/`Helper_Materialize` substituídos por stubs no teste).

Desempenho no 4v4: o hash passou a ler quatro bytes por passo e só roda nos quadros de checkpoint, e o histórico guarda só as diferenças entre quadros (um quadro completo a cada 8). No benchmark de PC (`ONLINE_STATE_BENCH=1`, oito lutadores, 40 helpers) o histórico caiu de 43 MB para 9 MB e o custo do netcode por quadro de 310 us para 215 us, sem contar o passo do motor. Nos celulares nada foi medido ainda: durante a luta o log traz linhas `Online perf` a cada 5 s com tempos de salvar, carregar, passo, hash e quadro inteiro, quadros acima de 16,6 ms e memória do histórico. O protocolo foi para 22 porque a função de hash mudou. Detalhes em `STATE_AUDIT.md`.

Os testes de `tests/rollback` usam uma luta de brinquedo deterministica (`tests/rollback/toysim.c`) com dois lutadores, projeteis, helpers, transicao de round, relogio, camera e gerador aleatorio. **Eles validam o algoritmo, nao a luta real do MugenA.**

- `rollback_tests`: mesma luta de 900 quadros com comandos na hora e com atraso/jitter de 1 a 6 ticks, com delay de entrada, e com atraso maior que o historico (a sessao espera, nao diverge). Compara o hash do estado por quadro com a execucao de referencia e informa o primeiro quadro divergente. Rollbacks cobrem quadros com projeteis/helpers e a transicao de round. Também cobre hash esparso, contadores de tempo e snapshots por diferença (estado grande de tamanho variável, rollbacks de todas as profundidades, bytes restaurados idênticos). Controle negativo: um snapshot sem os projeteis e detectado (primeiro quadro divergente: 3). Verifica que `replay=1` e passado exatamente nos quadros reexecutados.
- `group_tests` usa sockets UDP locais com três a oito participantes. Verifica a liberação de vaga, escolha de personagens, incompatibilidade de arquivos, recuperação de pacotes perdidos, pausa de rede, hashes após 320 quadros, revanche e nova seleção. Também cobre o resync em grupo: uma corrupção pontual reparada pelo replay, uma divergência que se repete no replay e exige o estado do host em vários pacotes, e um estado instalado errado, que encerra a partida, e a perda do histórico comum, que força a transferência direta.
- `netplay_tests`: handshake; perda de ate 30%, duplicacao de ate 30%, reordenacao e latencia de ate 80 ms; mensagens de incompatibilidade (motor, regras, arquivos compartilhados, cenario, personagem, largura logica, conteudo ausente); retomada após 72 s de suspensão simulada, interrupção de rede nos dois lados e saída voluntária; atraso de 700 ms (mostra "aguardando"); desync forcado (informa o intervalo de checkpoints onde divergiu); partida completa por sockets UDP reais em 127.0.0.1.

## Regras de rede ja definidas no codigo

- Comandos por quadro vao em datagramas nao confiaveis; cada pacote repete todos os comandos que o outro lado ainda nao confirmou (ate 32) e traz o numero do quadro. Nunca se espera a retransmissao de um pacote antigo.
- Mensagens de configuracao (HELLO, CONFIG, READY, REJECT, START) sao confiaveis (para-e-espera, reenvio a cada 100 ms).
- A simulacao nunca passa de `max_prediction` quadros a frente do ultimo comando remoto confirmado: se o atraso excede o historico, ela **espera** sem limite de tempo (mostra WAITING após 500 ms). Assim o historico sempre consegue corrigir uma previsao errada.
- Após o primeiro comando remoto, a luta retoma automaticamente quando os pacotes voltam, se a sessão continuar ativa. Durante a espera, use **Pause → Quit**. Também é possível segurar o comando **Start** por dois segundos. No joystick padrão, esse comando fica em **Select**. Se a rede estiver indisponível, o outro jogador pode precisar sair manualmente também. Os limites de carregamento e recuperação de desync continuam em vigor.
- A cada 16 quadros confirmados os dois lados trocam o hash do estado. Se diferirem, os dois entram em "dessincronizado" e o log informa `(ultimo checkpoint igual, primeiro diferente]`.
- No inicio: protocolo, motor, regras, hashes de arquivos compartilhados, cenario e de cada personagem, largura logica; semente inicial escolhida pelo host. Qualquer diferenca gera uma mensagem especifica (`Np_ReasonText`).
- A verificação inclui o DEF e o SFF do cenário, o modelo 3D com buffers e texturas externas e o ambiente declarado. Dos personagens, inclui DEF, CMD, CNS, AIR, estados, SFF, SND e paletas ACT encontradas. Personagens em ZIP são comparados pelo arquivo inteiro e pelo `stcommon` externo quando usado. A música do cenário e a arte do screenpack ficam locais.
- Ping (RTT suavizado), rollbacks, quadros refeitos e tipo de conexao (`connection_type`, para o EOS informar direta/retransmitida) ficam em `NpStats`.

## Mapa do estado da luta (para o adaptador `save`/`load`)

Verificado lendo `src/gameloop.c`, `src/round.c`, `src/game.h` e `src/player.h`. **Nao e uma lista completa**: o adaptador precisa auditar o resto antes de ser confiavel.

Ordem de um quadro de luta (`Screen_Run`): `Screen_ReadInput` -> `Game_ReadInput` -> `Match_Update` -> `Screen_Tick` -> `Game_Tick` (-> `Round_Tick`, que roda as maquinas de estado dos jogadores) -> desenho -> `g->frames++`. O ponto de injecao dos comandos e `Round_Tick`, onde `g->key_codes` (fila de codigos de tecla) e distribuida para `p->input` dos jogadores humanos via `Keys_FindCode`. Para o online, o adaptador deve preencher `p->input` a partir do comando do quadro em vez de usar essa fila, e dividir o laco em "simular" (`Game_Tick`/`Round_Tick`, sem desenho) e "desenhar".

Estado mutavel conhecido que a copia precisa cobrir (copia rasa de `GameVars` nao basta):

- `GameVars`: `frames`, `match_rng` (e `match_rng_seed`), `session_rng` se usado na luta, `pauses[][]`, `pause_kind`, `slow_counter`, `round_state`, `round_state_time`, `ko_state_time`, `over_end_time`, `camera_*`, `screen_left/right(_target)`, `camera_mode`, `envcolor_time`, contadores de combo, `player_id_next`, PalFX (`bg_palfx_def`, `all_palfx_def`, `palgroups` e `g_palFxSerial`), `explods`, afterimages, `key_codes`.
- `Player` (cada principal e helper, `players[first..last]`): todos os campos escalares (`pos`, `vel`, `life`, `power`, `state_no`, `state_time`, `var/fvar/sysvar`, `gethit_*`, `hitpause_*`, `input` + `cmd_state` + `cmd_active`, `sctrl_wait`...), mais **ponteiros que precisam de tratamento proprio**: `data` (personagem carregado, imutavel, so referencia), `power_ref`/`power_max_ref` (apontam para o lider do time), `input_keys`, `cmds`, `states`, `custom_*`, `enemy`/`last_enemy`/`gethit_attacker`/`gethit_isbound` (viram indices de jogador), `projectiles` (`ProjectileList` alocada), `targets` (`KeyedArray` alocado), animacao (`AnimState`), `afterimage`, `palfx_def`.
- Criacao/remocao de helpers e projeteis durante o quadro: o snapshot precisa recriar o conjunto de helpers vivos (alocacoes), nao so os valores.
- Efeitos externos a suprimir na reexecucao: som (`g->no_sounds`, ja respeitado por `Sound`/`sctrl.c`), tremor/vibracao, e qualquer escrita em log/console.

Estrategia sugerida: snapshot por serializacao campo a campo (indices no lugar de ponteiros) em um bloco de tamanho fixo por partida, com um teste que roda uma luta real no aparelho/emulador comparando `hash` por quadro entre execucao normal e com rollback forcado (a mesma tecnica do `toysim`, so que com o motor real). Esse teste precisa do motor compilado e de dois personagens, o que nao existe neste ambiente.

### Decisoes do adaptador (`online_state.c`)

- `Player` e copiado inteiro: os ponteiros para objetos que vivem a partida toda (personagem, estados, comandos, outros jogadores, `palfx`/`remap` do dono) voltam como estavam; so o que e alocado e muda (`anim`, `targets`, lista de projeteis) e copiado a parte.
- `KeyedArray` da luta tem capacidade fixa (`KeyedArray_Add` devolve -1 quando cheio); se `KeyedArray_Grow` for chamado, o restore refaz o tamanho e move ponteiros que apontam para dentro do proprio bloco (ex.: `remap = &remap_own` de um projetil).
- O hash usa so valores (sem ponteiros), para ser igual nos dois aparelhos; floats entram pelos bits, entao depende de os dois rodarem o mesmo binario ARM64.
- `OnlineState_Save` devolve erro se o estado crescer alem do reservado, em vez de truncar.

### Cobertura e limites do adaptador

1. Durante a luta online, a remoção de um explod preserva o SpriteSet privado do slot para reutilização. O limite continua sendo a capacidade da lista. O snapshot restaura os campos de ownpal, RemapPal e PalFX. Os sprites de desenho pertencem ao personagem ou ao fightfx. Os testes cobrem remoção por dono, por golpe, por índice e limpeza da lista, seguida de reutilização e rollback.
2. Os rastros ativos recuperam o histórico de quadros e o vínculo com o projétil. Os efeitos dos grupos ficam em Player e GameVars. O contador de série do renderizador continua avançando para evitar reutilização de identificadores. Validar em aparelhos com golpes que usam AfterImage e AllPalFX.
3. A revisão dos caminhos de round, jogadores, helpers, comandos, IA e câmera não encontrou outro contador estático de simulação além dos dois já capturados. Foram corrigidas omissões em cenários, IA, times e efeitos. Veja a [auditoria de estados](STATE_AUDIT.md), com cobertura, testes e limites.
4. O motor inicializa Lua e popula as constantes de `CharData.lua_ref` no carregamento. A simulação atual não executa scripts Lua de personagem por quadro. A fila do console descarta comandos locais, inclusive `lexec`, durante a partida online. Se forem adicionados callbacks Lua por quadro, o estado mutável desses scripts precisará de suporte próprio antes de habilitá-los no online.

## Formato de tela online

O formato da sala começa em **19.5:9** e pode ser alterado em **Host Match**. O convidado usa automaticamente o formato recebido. A câmera mantém a altura do 4:3, a escala de referência 960 e o zoom definido no cenário. Cada aparelho usa a altura de renderização escolhida no Options, com largura proporcional ao formato da sala.

| Formato | Coordenadas da simulação | Largura em 540p | Largura em 1080p |
|---|---|---|---|
| 4:3 | 960×720 | 720 | 1440 |
| 16:9 | 1280×720 | 960 | 1920 |
| 19.5:9 | 1560×720 | 1170 | 2340 |

O rasterizador escala sprites, fontes, primitivas, recortes e capturas. Isso vale para System, GLES e Vulkan. Menus e destinos auxiliares usam suas próprias coordenadas. A resolução local não entra no handshake.

Validação automatizada compara hashes quadro a quadro em uma luta sobre estruturas reais do motor nas quatro resoluções. Também verifica o tamanho físico dos destinos, projeção da câmera, restauração das variáveis do rasterizador, recortes e capturas. Falta validar visualmente as três opções de renderer nos aparelhos. Para o teste online, use 540p no host e 1080p no cliente, depois inverta, incluindo especiais, sombras, saltos, partidas em equipe e revanche.

Os formatos offline são **Smart Fit**, **4:3**, **16:9** e **19.5:9**. Original, Fit device e Stretch foram retirados. Configurações antigas migram para Smart Fit, preservando as escolhas antigas de 4:3, 16:9 e 4:3 Expanded (agora 19.5:9). O preenchimento refletido atua nas faixas adicionais do fundo, acompanha a camada atual e não amplia personagens. Céus com repetição nativa continuam usando essa repetição. A câmera dos formatos fixos não fecha o zoom para caber nos limites de um cenário curto.

Teste Arctic com o movimento do chão após cerca de 19 segundos e Daily Bugle durante as trocas de camadas após cerca de 35 segundos e os movimentos posteriores do cenário. Verifique também os dois cantos, saltos, especiais que substituem o fundo e partidas online com formatos offline diferentes salvos nos aparelhos.

### Compatibilidade de cenários

A análise de cobertura combina faixas opacas de imagens normais e animadas. Painéis adjacentes com o mesmo movimento são unidos antes de avaliar os limites da câmera. Quadros de animação podem ter dimensões, eixos, offsets e orientação diferentes. Só a região opaca comum a todos os quadros conta como cobertura garantida.

A verificação considera a escala do cenário, o formato Hires e o intervalo de zoom definido no DEF. Cada intervalo aceito usa a interseção dos limites de desenho em toda sua extensão. Quando necessário, o intervalo de câmera/zoom é subdividido, com orçamento limitado de verificações para evitar análise excessiva no carregamento. Controles sobre decorações independentes não invalidam automaticamente as outras camadas.

A opacidade é registrada antes de enviar a textura à GPU ou converter seu armazenamento. Índice zero é transparente em imagens indexadas, RGB é opaco e RGBA exige alpha 255 para garantir cobertura. A análise armazena até oito faixas opacas de largura completa por sprite. Transparência parcial não é tratada como cobertura garantida.

O preenchimento de apoio também pode usar um fundo animado, acompanhando o quadro atual, seus offsets e flips. O cálculo de escala dos fundos Hires foi corrigido para não aplicar a redução duas vezes. O piso parallax do System agora usa a resolução física local durante o desenho das linhas, mantendo as coordenadas originais da luta.

O log `Stage view:` registra a largura pedida, a largura visível e o caminho usado. `composite` indica cobertura confirmada pela composição, `reflected` indica apoio refletido, `width-check` indica a verificação simples de largura e `unverified` indica que a visão fixa foi preservada sem confirmação de cobertura nativa. No online a decisão visual nunca modifica o campo de visão compartilhado.

Casos com 3D, janelas de recorte, positionlink, controladores que mudam a cobertura e interpolações complexas continuam conservadores. Nem toda máscara pode ser representada pelas faixas armazenadas. Isso pode exigir preenchimento ou uma visão menor no Smart Fit offline. O código não presume compatibilidade universal.

A análise inclui recortes por `window` e `maskwindow`, a posição e o movimento herdados por `positionlink` e os limites de deslocamento de `PosSet`. O preenchimento anterior continua disponível quando a cobertura não pode ser comprovada, como em modelos 3D e camadas com movimento ilimitado.

Testes automatizados cobrem mosaicos RGB, lacunas reais em RGBA, animações com eixos/offsets/flips diferentes, Hires, zoom autoral, um parallax centrado estático e a composição animada do tipo ManhattanSewer. O desenho parallax do System também é verificado em 540p, 720p, 900p e 1080p sem alterar os hashes da luta. Validar nos aparelhos os cenários enviados, incluindo cantos, saltos altos, especiais e mudanças tardias de animação.

## Melhorias planejadas do netcode

O host via EOS escolhe o atraso durante a seleção. O protocolo recupera divergências transitórias em LAN e EOS, inclusive em salas com três ou mais aparelhos.

- [x] Comparar ping dos dois aparelhos e medir jitter e perda de pacotes nos dois sentidos com testes de instabilidade reproduzíveis.
- [x] Escolher o delay inicial de 2 a 4 quadros via EOS com base no RTT da seleção.
- [x] Recalibrar o atraso entre revanches quando a qualidade da rede mudar.
- [x] Oferecer input delay manual em quadros e negociar o valor antes da luta.
- [x] Reduzir a diferença de quadros na Internet. Após 20 amostras novas consecutivas indicando vantagem persistente, o aparelho adiantado espera um tick de apresentação e continua enviando pacotes.
- [x] Recuperar eventos sonoros pontuais descobertos durante a reexecução e suprimir duplicatas do mesmo quadro.
- [x] Restaurar rastros de movimento, máscaras de tela e PalFX global no rollback local.
- [x] Preservar a alocação privada dos explods e testar a restauração de remapeamento e PalFX.
- [x] Isolar comandos locais do console e verificar o uso atual de Lua durante a simulação.
- [x] Revisar os caminhos restantes de estado do motor e ampliar snapshots de cenário, IA, times e efeitos. [Cobertura e limites](STATE_AUDIT.md); validação com conteúdo real continua necessária.
- [x] Tentar resync automático a partir do último checkpoint comum, repetindo os comandos confirmados e verificando os hashes.
- [x] Transferir campos do estado do host quando o replay falha e verificar o hash da luta antes de continuar.
- [x] Mostrar RESYNCING durante a recuperação, registrar as tentativas e desconectar se o limite de tempo ou de tentativas for atingido.

### Resolução e câmera planejadas

- [x] Permitir resolução de renderização independente por aparelho. Testes de câmera e hashes cobrem 540p, 720p, 900p e 1080p. Validar em aparelhos.

## Melhorias online implementadas para validação

- [x] P3 a P8 em Team VS e até quatro aparelhos nas campanhas cooperativas.
- [x] Lista de salas públicas do EOS com modo, ocupação, capacidade, atualização e entrada.
- [x] Hospedagem direta por IPv4 com porta UDP configurável.

## Melhorias futuras

### Options

Implementadas em `feature/melhorias-options`, no Options clássico (submenu **Extra Config**) e no Options de vidro (linhas novas em cada categoria, com rolagem). Os valores ficam em `mugen.cfg`. **Validar em aparelhos:** áudio, MSAA, Shaders, VSync e a tela de vidro só foram verificados por compilação e testes de host.

| Categoria | Opção | O que faz | Chave em `mugen.cfg` |
| --- | --- | --- | --- |
| **Game** | **Win Rounds** | Rounds para vencer em partidas Single (Arcade e VS Mode). `Default` usa o `match.wins` do `fight.def`; 1 a 9 substitui. | `[Options] WinRounds` |
| **Game** | **VS Screen Loading** | Ligada, mostra a tela VS enquanto a partida carrega. Desligada, vai direto à luta. | `[Options] VSLoading` |
| **Game** | **Turns Loading** | Ligada, a tela de carregamento (preta) aparece quando um lutador troca no Turns. Desligada, o último quadro permanece. | `[Options] TurnsLoading` |
| **Team** | **Win Rounds Simul** | Rounds para vencer em Simul (Team Arcade, Team Versus, Team Co-op). `Auto` usa o `fight.def`. | `[Options] WinRounds.Simul` |
| **Team** | **Win Rounds Turns** | Lutadores adversários a derrotar em Turns. `Auto` é o número de lutadores do time rival. | `[Options] WinRounds.Turns` |
| **Sound** | **Audio Ducking** | Abaixa a BGM enquanto toca a voz do locutor (round, fight, KO, win) ou de um lutador na intro e no fim do round, e a restaura depois. | `[Sound] AudioDucking` |
| **Sound** | **Stereo Effects** | Liga e desliga o pan estéreo dos efeitos. | `[Sound] StereoEffects` |
| **Sound** | **Panning Range** | Largura do pan, de 20 a 320 em passos de 20. | `[Sound] PanningWidth` |
| **Video** | **MSAA** | Off, 2x, 4x ou 8x na janela GL. Vale na próxima vez que o modo de vídeo for criado (reabra o app). | `[Video] MSAA` |
| **Video** | **Shaders** | Liga e desliga o passe de bordas suaves do Smart Fit no renderer GLES. | `[Video] Shaders` |
| **Video** | **VSync** | Aplica na hora; é a mesma chave `VRetrace`. | `[Video] VRetrace` |

No online, **Win Rounds**, **Win Rounds Simul** e **Win Rounds Turns** são ignorados e a partida usa os rounds do motor, para os dois aparelhos simularem a mesma luta. A **VS Screen Loading** não afeta o online, que já carrega direto. O código está em `src/options_ext.c` (valores e regras testados em `tests/simul/test_options.c`) e `src/audio_duck.c`.

### Compatibilidade de conteúdo: qual arquivo divergiu

Implementado em `feature/smart-fit` (protocolo 23). **Validar em aparelhos:** só foi verificado por testes de host com conteúdo simulado, nunca com personagens reais, e a segunda linha do seletor não foi vista na tela.

- Cada lutador, cenário e o conjunto compartilhado (`common1.cns` e o `fightfx.air` realmente carregado) é descrito por uma lista de arquivos (`src/content_diag.[ch]`, `src/content_hash.[ch]`). O hash que o handshake compara é a dobra dessa lista (rótulo, presença e hash de cada arquivo). Se dois hashes diferem, as listas também diferem.
- Sem divergência, nada muda no tráfego. Ao detectar **Missing Content** ou **Mismatch**, o aparelho que detectou (o convidado, ou cada convidado no grupo) pede a lista da entidade divergente, uma por vez. O host monta a sua a partir dos próprios arquivos e responde. Os dois comparam e mostram o primeiro arquivo diferente, por exemplo `kfm: chars/kfm/kfm.cmd (cmd): conteudo diferente`, ou `kfm: falta chars/kfm/kfm.cmd` quando o arquivo não existe neste aparelho.
- O texto aparece numa segunda linha do seletor online, no status e no log (`Online: content mismatch (mask 0x...): ...`, uma vez por texto novo).
- Cobertura: `def`, `cmd`, `cns`, `anim`, `st`, sprites, sons, `st0` a `st9`, `stcommon` (inclusive o externo ao zip), paletas, e nos cenários o `def`, o `sff`, o modelo 3D com buffers e imagens e o ambiente.
- Limites: só o primeiro arquivo divergente é nomeado, com `(+N)` para os demais. Cada lista tem até 48 entradas; o excedente é dobrado na última, e a divergência ainda é detectada, mas sem nome. Um arquivo que existe só no outro aparelho é descrito sem nome, pois só ids viajam. Se a pergunta ou a resposta se perderem por 6 s, o texto fica vazio e vale a mensagem antiga. O ramo de personagens em zip e a leitura de modelos de `content_hash.c` não têm teste de host, pois dependem do motor e de arquivos reais.
- Testes: `content_diag_tests` (listas, hash, formato de rede, excedente, arquivos ausentes e extras), e cenários em `netplay_tests` (cmd, cns, sff do cenário, `fightfx.air`, ausentes no convidado, com 25% de perda) e `group_tests` (nomes no host e no convidado que detectou).

### Modos em consideração

- [ ] **Beat ’em Up.** Possível modo futuro.
- [ ] **Destruction.** Possível modo futuro.

## Próximas validações

Validar o lobby em dois aparelhos com e sem `online.cfg`, incluindo cancelamento, IP incorreto e nova tentativa.

### Internet via Epic Online Services

A compilação padrão inclui **Local Network** e **Direct IPv4**. O EOS acrescenta **Internet**.
A Epic cuida do login por dispositivo, da descoberta e do transporte. O jogo continua usando
a mesma seleção, votação, sessão de rollback e revanche. A conexão tenta P2P direto e admite
relay automático. O HUD mostra DIRECT ou RELAY junto à latência. O SDK é atualizado pelo loop da tela, fora da simulação.

Em **Browse Rooms**, use cima/baixo para escolher entre até 50 salas com vagas, **Z** para atualizar, **A** para entrar e **B** para voltar. A lista exibe modo, ocupação e código de oito dígitos. **Join by Code** abre a mesma sala pública. O código não é senha. O host aceita conexões dos membros da sala e os convidados se conectam somente ao host.

#### Compilar com o SDK Android 1.20.1.3

Use o cliente de jogo Peer2Peer, com Lobbies, do [Developer Portal](https://dev.epicgames.com/portal).
As consultas de Connect exclusivas de servidor não são necessárias. Use o mesmo produto, sandbox
e deployment nos dois aparelhos. O cliente distribuído no APK pode ser extraído. Nunca configure
credenciais de servidor ou administrativas. Respeite a [licença do SDK](https://onlineservices.epicgames.com/licensing).

No GitHub, em Settings → Secrets and variables → Actions, crie os secrets
`EOS_PRODUCT_ID`, `EOS_SANDBOX_ID`, `EOS_DEPLOYMENT_ID`, `EOS_CLIENT_ID`, `EOS_CLIENT_SECRET`
e `EOS_SDK_TOKEN`. Para esse último, use um token fine-grained do GitHub com acesso
somente ao repositório privado `Thalyson42/Eos_sdk` e permissão **Contents → Read-only**.
O workflow baixa `eos-sdk.zip` de um commit fixo e verifica o SHA-256 do arquivo.
Ao atualizar o SDK, atualize o commit e o hash no workflow.
Execute **Android → Run workflow** com a opção EOS em uma revisão confiável. Se a branch padrão
ainda não oferecer a opção, uma tag nova `eos-test-*` na revisão desejada também dispara a build.
PRs e pushes comuns mantêm LAN sem precisar dos secrets.

Para compilar localmente, exporte as cinco variáveis de cliente acima de forma privada, sem URL.
Na raiz do repo, execute:

```sh
python3 android/prepare_eos.py "/caminho/eos sdk.zip"
cd android
./gradlew assembleRelease -PmugenEos=1
```

O script prepara os headers, AAR e configuração em `android/eos/` (ignorada pelo Git).
O AAR exige API 23, compatível com o mínimo 24 do MugenA. A compilação inclui apenas arm64-v8a.

## Roteiro de teste em dois celulares

1. **Mesmo Wi-Fi**: celular A "Host Match", celular B "Join by IP" com o IP do A. Jogar 3 partidas completas.
2. **Wi-Fi contra 4G/5G**: com EOS, entre em Online → Internet → Host Match. Use cima/baixo para alternar entre **Screen Format** e **Input Delay**. Use esquerda/direita para mudar o formato ou escolher AUTO ou um atraso de 0 a 8 quadros. A cria a sala e B volta sem criar. Aguarde a entrada dos convidados. No outro aparelho escolha Join by Code. Digite o código com o teclado e use A para entrar. Cada jogador entra em um time e o host seleciona Start Match. Teste código errado, B, nova tentativa, luta e revanche. Inverta os papéis.
3. Em cada partida, anotar: desyncs (estado "dessincronizado" e o intervalo de quadros do log), ping medio/maximo, quadros refeitos por segundo, `connection` (direta/retransmitida), se houve "aguardando o outro jogador" e quando.
4. Repetir com personagens com projeteis e helpers e com troca de round no meio de rollback.

| Partida | Rede | Personagens | Ping medio/max | Rollbacks/s | Direta ou retransmitida | Desync (quadro) | Observacoes |
|---|---|---|---|---|---|---|---|

## Diagnóstico da luta online

O painel aparece automaticamente entre as barras de energia do HUD de vidro.
Em outros screenpacks, os mesmos dados aparecem em texto.

- **PING** mostra o tempo de ida e volta suavizado em milissegundos, incluindo a espera até o jogo ler os pacotes.
- **LOSS** estima a porcentagem de pacotes de comandos perdidos na recepção. Usa até 56 números de sequência e deixa os oito mais recentes em aberto para acomodar atrasos. O campo fica em "--" até haver amostras suficientes.
- **RB** mostra a maior quantidade de quadros refeitos em uma única correção no intervalo atual de um segundo. Os aparelhos podem exibir valores diferentes.
- **DLY** mostra o atraso de entrada em quadros via EOS. Em **AUTO**, padrão de cada nova sala, o host mede o RTT a cada 200 ms na seleção e usa o percentil 80 das últimas 16 respostas. Até 45 ms aplica 2 quadros, até 85 ms aplica 3 e acima disso aplica 4. Com menos de cinco respostas usa 2. A configuração vale para os dois lados e permanece fixa durante a luta. A LAN usa 2.
- **DLY manual**. O host escolhe de 0 a 8 quadros para os dois jogadores. O valor permanece fixo nas revanches. Valores menores reduzem o atraso dos comandos e podem aumentar os rollbacks. Cada quadro equivale a cerca de 16,7 ms a 60 FPS.
- **Revanche via EOS em AUTO**. O host guarda as últimas 16 amostras de RTT da luta, com intervalo mínimo de 500 ms. Com a janela completa e os dois aparelhos atualizados, a mediana acima de 50 ou 90 ms permite subir de 2 para 3 ou de 3 para 4 quadros. Para diminuir de 4 para 3 ou de 3 para 2, o percentil 80 deve ficar em até 80 ou 40 ms, respectivamente. O host comunica o valor no início da revanche, com mudança máxima de um quadro. Se faltar histórico ou suporte do outro aparelho, o atraso anterior é mantido.
- **CHECKING** aguarda a primeira comparação de estado. **SYNC OK** indica que o último checkpoint comparado coincidiu. **WAITING** indica espera pelo outro aparelho. **RESYNCING** indica uma tentativa de corrigir uma divergência entre os estados da luta. Em caso de **DESYNC**, o título mostra por oito segundos o quadro em que a divergência foi detectada.

Ao encerrar a luta, procure "Online: host" ou "Online: guest" em mugen.log.
O resumo inclui o último checkpoint válido, o último ping e a perda recente,
os totais de correções e quadros refeitos, a maior correção e as esperas da simulação.
Também registra o atraso (delay), a variação suavizada entre amostras consecutivas de RTT
(jitter_ms), os eventos de áudio novos na reexecução (recovered_sounds) e as esperas para
compensar o avanço de um aparelho (pace_holds).

Para testar em redes diferentes, alterne o host entre Wi-Fi e 4G. Compare jabs rápidos,
impactos na defesa e golpes com vários acertos. Verifique se as vozes e os impactos
saem uma vez por evento em cada celular. Um som já reproduzido não pode ser desfeito.
Sons contínuos e anúncios permanecem silenciados durante a reexecução.

### Investigando uma dessincronização

Atualize todos os aparelhos para o protocolo 24. Ao detectar hashes diferentes, cada aparelho restaura o estado local do último checkpoint comum, verifica o hash restaurado e repete os comandos confirmados até o quadro divergente. Os quadros especulativos posteriores são recalculados pelas mesmas regras do rollback. Os aparelhos trocam números de quadro e hashes. O HUD mostra **RESYNCING** enquanto aguarda a resposta e **SYNC OK** após a confirmação.

O histórico cobre 32 quadros. Os buffers são dimensionados conforme o estado salvo e reutilizados durante a luta. As tabelas de projéteis, efeitos e IA gravam apenas os itens ocupados. O `mugen.log` registra o total alocado em `rollback history`, os bytes de snapshots salvos e o espaço temporário (`scratch`).

A etapa de replay tem até dois segundos. Se os hashes após o replay diferirem, o host tem até quatro segundos para enviar a correção e receber a confirmação. O estado portátil comporta até 128 KiB. O host envia lotes de até 12 pacotes de 512 bytes e repete o envio enquanto aguarda a confirmação. O cliente reúne os fragmentos mesmo que cheguem fora de ordem, valida as identidades existentes e confere o hash da luta antes de avançar.

A correção inclui RNG, relógio, variáveis, impactos e estado de movimento de lutadores, helpers, projéteis, Explods e animação 2D do cenário. Um helper que existe em apenas um aparelho pode ser criado ou removido a partir do manifesto do host, com seus tempos de movimento durante Pause e SuperPause. Quando o histórico comum expirou ou foi descartado na troca de lutador em Turns, o host envia diretamente o estado confirmado. Estruturas incompatíveis de projéteis, Explods e IA, arquivos diferentes e helpers cujo pai já sumiu ainda podem impedir a recuperação. Procure por `Online: resync` no log para identificar tentativas e recuperações concluídas.

O rollback restaura também o histórico de impactos por atacante, os impactos pendentes e a transição de round. Durante a luta online, somente os comandos sincronizados alimentam os personagens.

O número em DESYNC identifica o checkpoint divergente. Guarde o mugen.log dos dois aparelhos antes de abrir o jogo novamente. Compare as linhas "Online trace" do mesmo quadro nos dois arquivos. O log mostra até 16 quadros terminando no checkpoint, com hash, RNG, round, fase, tempo da fase, transição e dados de cada jogador (máscara de comandos em hexadecimal, estado, tempo no estado, vida, energia e último identificador de golpe do adversário principal).


### Testar desync em dois aparelhos

Gere o APK pelo workflow **Android diagnostic APK**. Marque **eos** para
testar entre Wi-Fi e 4G com os mesmos secrets do workflow Android. Se for
usar uma tag, use uma nova tag `diag-*-eos` para EOS ou `diag-*` para LAN.
Instale o APK de diagnóstico nos dois aparelhos e entre na mesma luta.

1. Quando aparecer **SYNC OK**, abra **Pause** e pressione **Z** ou **F7** no menu para abrir o **Online Debug**.
   Use cima/baixo e **A** para escolher, ou **B** para fechar. A luta continua
   enquanto o painel estiver aberto.
2. Em só um aparelho, selecione **Force Desync**. A build altera o estado
   local em um quadro que o netcode compara. A luta deve retomar e mostrar
   **RESYNC OK** por alguns segundos. Repita quatro vezes na mesma partida.
   O HUD de diagnóstico indica em **SYNC** o total de recuperações e em **HOST**
   quantas delas precisaram de dados do host.
3. Em uma nova partida, selecione **Force Persistent Desync** em só um
   aparelho. O erro persiste no replay. A correção do host deve permitir que
   ambos continuem jogando com **SYNC 1 HOST 1**. Repita invertendo os papéis.
4. Em outra luta, alterne **Simulate Packet Loss** (20%) e **Simulate Latency**
   (+150 ms). Cada opção afeta apenas os pacotes de comandos enviados pelo
   aparelho em que foi ativada. Aperte **A** novamente para desativar. Compare
   os indicadores de rede e o rollback com e sem os efeitos.


### Diagnóstico bidirecional

No **Online Debug**, as três linhas finais mostram medições ao vivo.
**Ping Local - Peer MS** compara os tempos de ida e volta medidos pelos dois
aparelhos. **Jitter In - Out MS** mostra a variação suavizada dos intervalos
de entrega dos comandos, descontando o intervalo de envio. **Loss In - Out PCT**
mostra a porcentagem de pacotes perdidos. O primeiro número corresponde à
entrada e o segundo à saída, medida pelo adversário. Cada aparelho envia um
resumo a cada 250 ms. Após 1,5 s sem atualização, os valores remotos mostram
traços. As últimas medições também ficam no mugen.log.

Ative **Simulate Jitter** em apenas um aparelho por dez segundos. O jogo repete
um padrão de atrasos de 0 a 80 ms nos pacotes de comandos enviados. Compare
a saída desse aparelho com a entrada do outro. Desative com **A**, repita com
**Simulate Packet Loss** e depois com as duas opções juntas. Inverta os papéis.
