# Menu inicial do MugenA

O menu em anel é a tela inicial do Android. Use esquerda e direita ou cima e baixo no teclado, no controle ou no direcional virtual. Confirme com os botões de jogo ou Start. Os nomes, as opções ocultas, os sons e a música vêm do motif ativo. F1 abre a caixa de informações.

A imagem de fundo, o logotipo e os 11 ícones originais são sprites indexados de 8 bits no arquivo `mugena-title.sff`. O CMake incorpora esse arquivo em `libmugen.so`, de modo que as pastas de jogo importadas continuam funcionando sem arquivos adicionais. Ao trocar a arte no SFF, preserve a associação entre grupos e números e recompile o app.

| Sprite (grupo, número) | Conteúdo | Eixo |
| --- | --- | --- |
| (0, 0) | Fundo, originalmente 640 × 360 | Canto superior esquerdo |
| (0, 1) | Logotipo MugenA | Centro da imagem |
| (1, 0) | Arcade | Centro da imagem |
| (1, 1) | VS Mode | Centro da imagem |
| (1, 2) | Team Arcade | Centro da imagem |
| (1, 3) | Team Versus | Centro da imagem |
| (1, 4) | Team Co-op | Centro da imagem |
| (1, 5) | Survival | Centro da imagem |
| (1, 6) | Survival Co-op | Centro da imagem |
| (1, 7) | Training | Centro da imagem |
| (1, 8) | Watch | Centro da imagem |
| (1, 9) | Options | Centro da imagem |
| (1, 10) | Exit | Centro da imagem |

O índice zero é transparente. Os ícones padrão têm 64 × 64 pixels. `src/title_ring.c` define a projeção, o tamanho aparente dos ícones e a posição da legenda. O menu usa a API de sprites do engine, inclusive quando o quadro é apresentado por GLES ou Vulkan.

## Ilustrações no anel

Importe as ilustrações como sprites indexados de 8 bits no grupo 2, usando o mesmo número da opção na tabela. Use `(2, 7)` para **Training**, `(2, 8)` para **Watch** e `(2, 9)` para **Options**. Posicione o eixo no centro horizontal da borda inferior ou na linha dos pés, quando visíveis, e use o índice zero para áreas transparentes. Na resolução de referência de 640 × 360, o lado maior da imagem ocupa até cerca de 123 pixels na posição frontal. A escala respeita a proporção tanto das imagens verticais quanto das horizontais.

O anel ajusta a altura e apoia as artes na órbita quando há uma ilustração visível do grupo 2. Cada opção sem uma ilustração continua usando seu ícone do grupo 1. Recompile o Android após atualizar `mugena-title.sff`.

## Vídeos MP4 no Android

Coloque os clipes em `data/title-ring/` dentro da pasta de jogo escolhida no launcher. Cada vídeo é opcional e pode ser instalado ou trocado sem recompilar o APK. Volte ao menu após colocar os arquivos. Os vídeos tocam em loop e sem som em todas as opções com MP4, inclusive durante a rotação do anel. Mudar a seleção altera a qualidade da prévia e mantém o vídeo na posição de reprodução em que estava. A ilustração estática aparece enquanto o primeiro quadro carrega ou quando o vídeo não pode ser aberto.

| Arquivo | Opção |
| --- | --- |
| `arcade.mp4` | Arcade |
| `versus.mp4` | VS Mode |
| `team-arcade.mp4` | Team Arcade |
| `team-versus.mp4` | Team Versus |
| `team-coop.mp4` | Team Co-op |
| `survival.mp4` | Survival |
| `survival-coop.mp4` | Survival Co-op |
| `training.mp4` | Training |
| `watch.mp4` | Watch |
| `options.mp4` | Options |
| `exit.mp4` | Exit |

Use nomes em minúsculas conforme a tabela. Para maior compatibilidade, use H.264 com cor SDR e formato YUV 4:2:0 de 8 bits. O menu preserva a proporção do vídeo. A opção selecionada usa até 384 pixels no lado maior e cerca de 24 quadros por segundo. As demais usam até 192 pixels e cerca de 12 quadros por segundo. A quantidade de vídeos que podem rodar juntos depende dos decodificadores e do desempenho do aparelho. A versão com renderização por software usa uma paleta de 252 cores.

## Tema na pasta do jogo (como um motif)

Ao abrir o menu, o motor grava `data/title-ring/title-ring.sff` (a mesma arte embutida) e um `README.txt` na pasta do jogo, se ainda não existirem. A arte é lida desse arquivo, procurado como qualquer arquivo de motif: na pasta do motif, depois em `data/`, depois na raiz. Edite o `.sff` à vontade; se ele sumir ou estiver inválido, vale a cópia embutida. Para outra arte ou para desligar o anel, adicione ao `system.def` do motif:

```
[Title Ring]
enabled = 1        ; 0 = a tela inicial do próprio motif (fundo e menu dele)
spr = title-ring/title-ring.sff
```

