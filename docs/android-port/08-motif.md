# Menu, seleção e HUD no MugenA

As extensões são opcionais e usam arquivos do próprio jogo. Os trechos abaixo mostram chaves para acrescentar às seções do motif ativo. Mantenha as demais chaves e use os números dos recursos do seu SFF, SND e das suas ações AIR. Reabra o jogo depois de editar os arquivos DEF.

## Teste rápido

1. Coloque uma imagem em `data/title-ring/arcade.png` ou `data/title-ring/arcade.jpeg` na pasta do jogo e reabra o MugenA. No Espelho com roleta, destaque Arcade e confira a imagem dentro do vidro.
2. No `system.def`, acrescente `face.slide = 10,40` e `select.timer = 30` em `[Select Info]`. Confira a entrada dos retratos e a contagem ao abrir o VS.
3. Em `fight.def`, crie `[Simul Powerbar]` com `individual = 1` e `spacing = 0,-12`. Em Simul, confira se o gasto de energia de P3 preserva a energia de P1. Ajuste o espaçamento conforme a posição da barra original. Remova a seção para voltar à energia compartilhada.

## Menu inicial

No Espelho com roleta, `menu.preview.mirror = 1` em `[Title Info]` ativa as imagens abaixo. A ordem de preferência é `.png`, `.jpg` e `.jpeg`, independentemente de maiúsculas e minúsculas no nome e na extensão. O jogo carrega a imagem do modo selecionado depois que a roleta para. O recorte central preenche o vidro e preserva a proporção, a moldura e as opções. Sem imagem válida, continua a arte padrão. A configuração vem ativa em `system.def` e `system-64.def` e funciona no Android e no Windows. É específica para as dimensões da arte do Espelho.

Nos motifs que usam a prévia externa do Android em vez dessa configuração, o Android procura o primeiro arquivo existente na ordem `.mp4`, `.png`, `.webp`, `.jpg`, `.jpeg`, com extensões minúsculas. Apenas a opção em destaque é decodificada. O vídeo é mudo e se repete. Imagens estáticas têm até 1024 pixels no lado maior após a redução e usam preto nas partes transparentes. A mídia é centralizada atrás das opções, com proporção preservada. Use sprites do SFF para transparência.

| Nome base em `data/title-ring/` | Chave após `menu.preview.` |
|---|---|
| arcade | arcade |
| versus | versus |
| team-arcade | teamarcade |
| team-versus | teamversus |
| team-coop | teamcoop |
| survival | survival |
| survival-coop | survivalcoop |
| training | training |
| watch | watch |
| online | online |
| options | options |
| exit | exit |

```ini
[Title Info]
menu.horizontal = 0
menu.preview.slide = 12,48
menu.preview.arcade.anim = 8000
menu.preview.arcade.offset = 120,108
menu.preview.arcade.snd = 50,0
menu.preview.versus.spr = 8010,0
menu.preview.versus.offset = 120,108
menu.preview.versus.snd = 50,1

[Begin Action 8000]
8000,0, 0,0, 6
8000,1, 0,0, 6
```

- `menu.horizontal = 1` usa esquerda e direita para navegar. O posicionamento continua sob controle de `menu.pos` e `menu.item.spacing`.
- `.slide` recebe a duração em ticks e a distância horizontal em unidades do motif. Duração zero desliga a transição. A mídia externa começa a deslizar quando chega o primeiro quadro.
- Enquanto não há quadro externo, o motor mostra o sprite ou ação do `system.def` e, na falta deles, o fundo normal. O som da opção toca ao mover o cursor, junto com o som padrão do menu.
- As imagens externas do Espelho são opcionais. O recorte usa a geometria da arte em `docs/motif/menu-espelho`.

## Seleção de personagens

```ini
[Select Info]
select.timer = 30
select.hold = 24
face.slide = 10,40
cell.1.variants = 2,3
cell.1.switchtime = 0
cell.1.icon.anim = 8100
cell.1.face.anim = 8110
cell.1.done.anim = 8120
cell.1.cursor.anim = 8130
cell.1.snd = 60,0
cell.2.snd = 60,1
stage.announce.group = 70
```

A numeração começa em 1 no canto superior esquerdo, da esquerda para a direita e de cima para baixo. Conte também espaços vazios e aleatórios.

- **Variações**. Start alterna entre a célula original e até 16 outras posições do elenco. As posições de origem continuam na grade. Referências repetidas, vazias, aleatórias ou fora da grade são ignoradas. A troca é direta, sem encadear listas. Se os dois lados estiverem na mesma célula, o ícone acompanha o primeiro cursor e cada retrato mostra a sua escolha. Sair da célula reinicia a escolha manual.
- **Troca automática**. Use `cell.1.switchtime = 120` para alternar a cada dois segundos a 60 Hz. O tempo conta desde a abertura da seleção. A confirmação fixa a variante, inclusive a voz e o mapeamento de paletas. O botão Z mantém sua função.
- **Arte**. Cada variante usa as chaves de sua própria posição. `icon` substitui a miniatura, `face` o retrato, `done` o retrato confirmado e `cursor` o cursor ativo. Aceitam `.spr` ou `.anim` do motif, além de `.offset`, `.scale` e `.facing` na camada 0. O retrato segue a posição e orientação da face daquele lado. Sem arte própria, permanecem os recursos normais do jogo.
- **Tempo**. `select.timer` em segundos a 60 ticks por segundo limita cada escolha de equipe, personagem e cenário. Ao expirar, confirma a opção atual. Uma célula vazia leva ao primeiro personagem. Cada novo integrante recebe o prazo completo. O padrão é zero, sem limite. `select.hold` define a duração mínima em ticks depois que os dois lados terminam, antes de sair. Demonstrações automáticas ignoram os limites.
- **Vozes**. Os pares `.snd` são grupo e número do SND do motif. O anúncio do cenário usa o grupo escolhido e o índice na lista de cenários, começando em zero. Na escolha aleatória, o anúncio usa o cenário sorteado para a luta.

## Personagens escondidos

No `select.def`, `hidden=1` esconde o personagem da seleção, como `music`, `stage` e `order`. A palavra do stage pode ser omitida:

```ini
[Options]
arcade.maxmatches = 6,0,1,0,0,0,0,0,0,0

[Characters]
kfm
boss, hidden=1, order=3
kfm2, stages/arena.def, hidden=1, order=3, music=sound/boss.mp3
```

- O personagem escondido é carregado, mas não ocupa casa da grade. O cursor, o sorteio **Random** e as páginas da seleção nunca o encontram. No online, o outro aparelho também não consegue escolhê-lo.
- Ele continua sendo um adversário do Arcade pelo `order=`. No exemplo, o Arcade enfrenta 6 lutadores de `order=1` e termina com 1 de `order=3`. Sem `order=`, ele entra no sorteio comum do Arcade, como qualquer outro personagem. Use `arcade.maxmatches` (ou `team.maxmatches`) para dizer quantos de cada ordem aparecem.
- O Survival, o modo Demo e os sorteios de equipe da CPU também ignoram os escondidos.
- O VS e a vitória mostram o retrato e o nome dele normalmente. A engine guarda a casa dele depois do fim da grade.
- A linha pode vir em qualquer ponto de `[Characters]`, inclusive depois de a grade encher. Os personagens normais que não cabem na grade continuam ignorados.
- `hidden=0` ou a ausência da chave mantém o comportamento de sempre. `randomselect` não pode ser escondido.
- Os dois aparelhos do online precisam ter o mesmo `select.def`, como já acontece com a ordem do elenco.

## HUD e equipes simultâneas

Em `fight.def`, cada lado usa o layout da sua quantidade de lutadores. À esquerda ficam P1, P3, P5 e P7. À direita, P2, P4, P6 e P8. Uma luta 3×4 pode combinar o layout 3 na esquerda com o 4 na direita.

```ini
[Simul Lifebar 3]
p5.pos = 12,44
p5.range.x = 0,96
p5.bg0.spr = 900,0
p5.mid.spr = 900,1
p5.front.spr = 900,2

[Simul Face 4]
p8.pos = 304,58
p8.face.spr = 9000,0
p8.face.facing = -1
p8.face.scale = .5,.5

[Simul Name 4]
p8.pos = 284,63
p8.name.font = 1,0,-1

[Simul Powerbar]
individual = 1
spacing = 0,-12
p7.pos = 8,170
p8.pos = 312,170

[MugenA HUD]
item1.player = 8
item1.members = 4
item1.anim = 9200
item1.offset = 290,64
item1.layerno = 1
item2.player = 5
item2.font = 1,0,1
item2.text = "{life}"
item2.offset = 20,50
item2.layerno = 2
```

- Os grupos `Simul Lifebar`, `Simul Face` e `Simul Name` aceitam os sufixos ` 3` e ` 4`. Cada `pN.pos` presente no grupo específico substitui a entrada completa daquele jogador para esse componente. Inclua também sprites, escala, fonte ou faixa de preenchimento conforme o componente. As posições não definidas usam as regras do [Simul expandido](07-simul-expandido.md).
- `individual = 1` separa o saldo de energia, o limite, os gastos e o contador de cada lutador. Helpers usam o saldo de quem os criou. A barra de cada lado herda `[Powerbar]` com deslocamento `spacing` por integrante, por padrão `0,-12`. A chave `pN.pos` reposiciona uma barra herdada. Para substituí-la, declare `pN.range.x`, `pN.pos`, os fundos e `pN.front`. O contador herda o do lado se `pN.counter` não for definido. Os lados com um só personagem usam o visual padrão.
- `[MugenA HUD]` aceita `item1` a `item16` com sprite, ação ou texto. As camadas são 0, 1 e 2. Os itens são desenhados antes das barras da mesma camada. O filtro `.player` exige a presença daquele jogador e `.members` restringe o tamanho do lado correspondente. Sem jogador o elemento é global. Em itens vinculados a um jogador, use o texto completo `"{life}"` ou `"{power}"` para mostrar o valor atual.

## Verificação

No Linux, execute os testes de `tests/simul` com CMake e CTest. O alvo `motif_tests` lê seções em memória, executa o roteiro da seleção e verifica escolhas independentes, paleta, som, tempo, leitura do HUD, combinações de equipes e energia. A conferência visual exige o jogo e um dispositivo Android.

## APK para avaliar o HUD de vidro v2

Na pasta `android`, execute `./gradlew -PmugenHudTest=1 -PmugenVersionCode=2 -PmugenVersionName=0.1.0-hud2 assembleDebug`. O arquivo `app/build/outputs/apk/debug/MugenA-HUD-debug.apk` instala o **MugenA HUD** com o sufixo `.glasshud`. A compilação comum mantém o HUD do motivo em uso.

Copie `data/MugenA/hud-v2.def` e `data/MugenA/hud-v2.sff` para os mesmos caminhos na pasta do jogo. O APK de teste carrega os dois arquivos ao ler a definição da luta. Se um dos arquivos estiver ausente, a engine usa o HUD habitual. Esta etapa testa apenas a interface da luta e exige a versão v2 do aplicativo de teste. Para isolar configurações e saves, escolha uma cópia da pasta do jogo.

- Em **Team Arcade** ou **Team Versus**, selecione **Simul** e ajuste o tamanho de cada equipe com o direcional horizontal. Confira também **Versus** para o 1×1.
- As posições em `hud-v2.def` usam uma área de 1280×720. O 2×2 tem duas barras de vida de 23 pixels de altura por equipe. No 3×3 e no 4×4, `spacing` define a distância horizontal entre os centros dos retratos. Os IDs são os índices de jogador da engine, com ímpares à esquerda e pares à direita.
- A vida tem 40 intervalos e produz estilhaços ao zerar. O retrato (9000,0 ou 9000,1) e seus reflexos perdem a cor até o lutador recuperar vida. A energia acompanha o saldo individual ou compartilhado do jogo. A fonte cobre A a Z, dígitos, espaço e hífen.
- Enquanto o HUD de teste estiver ativo, ele substitui o desenho das barras, retratos, nomes, tempo, vitórias e sobreposições de `[MugenA HUD]`. O menu e a seleção continuam os da instalação escolhida.

Para regenerar os dois arquivos em `data/MugenA` a partir de `docs/motif/menu-espelho/fight.html`, execute `python3 tools/glass-hud/pack.py` na raiz com Playwright para Python e Chromium instalados. O script exporta os recortes e as posições de `export.js` em SFF v2 indexado e DEF. A geração substitui ajustes manuais nesses dois arquivos. Para testar alterações na arte e nas posições, copie os dois arquivos atualizados e reinicie o jogo.
