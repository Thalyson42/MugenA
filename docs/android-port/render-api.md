# API do renderer (`src/render/renderer.h`) — P6

Interface única entre o motor e o desenho. O motor nunca olha o modo de renderer (`g_renderMode`) para saber **como** desenhar: ou chama uma **operação** da tabela `Renderer` (`g_renderer->...`) ou pergunta uma **capacidade** (`Renderer_Has(RENDERER_CAP_...)`). Decisão: D-050.

## Backends

| Tabela | `g_renderMode` | Arquivo | O que é |
|---|---|---|---|
| `g_rendererSystem` | `RENDER_SYSTEM` (0) | `render/renderer_soft.c` | software, superfícies SDL RGB565 (**é o do Android**) |
| `g_rendererGlScreen` | `RENDER_OPENGL_SCREEN` (1) | `render/renderer_gl.c` | desenho em software; o buffer de tela é mostrado como uma textura GL |
| `g_rendererGl` | `RENDER_OPENGL` (2) | `render/renderer_gl.c` | GL 2.x (Windows); o P7 acrescenta GLES, o P8 Vulkan |
| `g_rendererNone` | 3 (inalcançável: `system.c` só aceita 0..2) | `render/renderer.c` | tudo vazio; mantém o tamanho 4 de `GFX_RENDERER_COUNT` |

`Gfx_SelectRenderer(mode)` (`gfx.c`, endereço original 0x0046C190) chama `Renderer_Select(mode)`: guarda `g_renderer` e copia as operações de desenho para os ponteiros `g_gfx*` que o motor já usava (`g_gfxPutPixel`, `g_gfxFillRect`, `g_gfxPresent`, ...). Os chamadores desses ponteiros **não mudaram**. As tabelas antigas `g_gfx*Fns[4]` (0x00500d9c..0x00500ed0) deixaram de existir; a tabela nova é a coluna de cada backend.

**Custo:** a indireção é **por operação de desenho** (um sprite, um retângulo, um present), nunca por pixel. Os laços de pixel (`softrender.c`, `softblend.c`, NEON do P5) não chamam nada daqui e **não foram tocados**. `Sprite_Draw` ganhou uma chamada indireta por sprite (antes era um `if` seguido de chamada direta).

**Resolução:** nada aqui fixa 1280x720. Larguras e alturas são parâmetros (`target_create`, `resize`) ou vêm da configuração (`g_video*`, `g_target*`). O item 7 de `06-melhorias-futuras.md` (enquadramento/resolução interna) não exige mudar a API.

## Operações (`Renderer`)

Uma operação `NULL` significa "nada a fazer" em: `init`, `deinit`, `resize`, `setup_view`, `bind_screen`, `clip_changed`, `clear_window`, `capture`. As demais são sempre preenchidas. As operações de textura só são chamadas com `RENDERER_CAP_TEXTURES`; `target_bind` só para alvo-textura.

| Grupo | Operação | Contrato | Software | GL (2) | OpenGLScreen (1) |
|---|---|---|---|---|---|
| Janela | `init()` | depois de `SDL_SetVideoMode`; 0 = falha | — | `Gl_Init(1)` | `Gl_Init(0)` |
| | `deinit()` | `Video_Deinit` | — | `Gl_Deinit` | `Gl_Deinit` |
| | `resize(w,h)` | evento `SDL_VIDEORESIZE` (`Video_OnResize`) | `Video_ResizeSystem` | `Video_ResizeGl` | `Video_ResizeGlScreen` |
| | `setup_view()` | refaz a projeção a partir de `g_gl*`/tamanho do alvo (stages 3D) | — | `Gl_SetupView` | — |
| Textura | `max_texture_size()` | maior lado de textura; sprite maior é reduzido | — | `g_glMaxTextureSize` | — |
| | `tex_create()` / `tex_free(t)` / `tex_delete(t)` | objeto de textura; `free` solta GPU e objeto; `delete` só a GPU (0 se ainda referenciada) | — | `GlTex_Create/Free/Delete` | — |
| | `tex_upload_2d(t,w,h,bpp,pixels)` | 8 (índice), 16, 24, 32 bits; `pixels==NULL` só aloca | — | `GlTex_Upload2D` (argumentos reordenados) | — |
| | `tex_upload_palette(t,rgba256)` | 256 cores RGBA; 1D (GL 2.x) ou 256x1 2D (GLES) | — | `GlTex_Upload1D` | — |
| | `tex_bytes(t)` | memória de vídeo usada (estatística) | — | `GlTex.size` | — |
| Alvo | `target_create(spr,depth,w,h)` | alvo `w`x`h` como sprite (`Sprite_Init` OWN); 0 = falha | `Soft_TargetCreate` (superfície SDL) | `Gl_TargetCreate` (`GlVbuf_Alloc`, textura + profundidade) | igual ao software |
| | `target_bind(tex)` | desenha na textura-alvo; 0 = falha | `Soft_TargetBind` (sempre 0) | `GlVbuf_Bind` | igual ao software |
| | `bind_screen()` | volta para a janela: FBO 0, viewport, projeção | — | `Gl_BindScreen` | — |
| | `clip_changed()` | `g_clip*` mudou (recorte) | — | `Gl_ApplyClipRect` | — |
| Desenho | `draw_sprite(set,spr,dp)` | sprite com `DrawParams`, PalFX global, remap de paleta e blend | `Sprite_DrawSoft` | `Sprite_DrawGL` | `Sprite_DrawSoft` |
| | `clear`, `put_pixel`, `add_pixel`, `invert_pixel`, `draw_line`, `draw_line_add`, `draw_rect`, `draw_rect_add`, `draw_rect_blend`, `draw_rect_sub`, `fill_rect`, `fill_rect_add`, `blend_rect`, `fill_rect_sub` | primitivas 2D; assinaturas em `renderer.h` | `Gfx_Soft*` (`prim.c`) | `Gfx_Gl*` (`prim.c`) | `Gfx_Soft*` |
| Saída | `capture()` | RGBA malloc'ado do alvo, de cima para baixo; `NULL` = não suporta (capturas usam a superfície do alvo) | — | `Gl_Capture` | — |
| | `present(set,spr,x,y,w,h)` | mostra o buffer de tela na janela e troca o buffer | `Gfx_Present` | `Gl_Present` | `GlScreen_Present` |
| | `swap()` | troca de buffer da janela | `SDL_Flip` | `SDL_GL_SwapBuffers` | `SDL_GL_SwapBuffers` |
| | `clear_window()` | limpa a janela depois da troca | — | `Gl_ClearWindow` | — |

**Fade, barras (letterbox/fade do motif) e PalFX:** não são operações próprias; são compostos de `fill_rect`/`blend_rect`/`fill_rect_add`/`fill_rect_sub` (`Fade_*`) e do PalFX global lido por `draw_sprite` (`g_palFx*`). Um backend novo só precisa respeitar esses dados.

**Helpers para backends** (`renderer.h`): `Gfx_PresentBegin` (roda o gancho de pré-apresentação e devolve a superfície SDL do buffer de tela) e `Gfx_PresentEnd` (`swap` + `clear_window` quando `VIDEO_HWBLIT` e duplo buffer), `Soft_TargetCreate`, `Soft_TargetBind`.

## Capacidades (`Renderer.caps`)

| Bit | Significado | Software | GL | OpenGLScreen |
|---|---|---|---|---|
| `RENDERER_CAP_TEXTURES` | sprites, paletas e texto vivem em texturas | não | sim | não |
| `RENDERER_CAP_GL_CONTEXT` | a janela é um contexto GL (`SDL_OPENGL`, vsync por `SDL_GL_SetAttribute`) | não | sim | sim |
| `RENDERER_CAP_NATIVE_COLORS` | cor de primitiva é `0x00BBGGRR` (`Video_MapRGB`), não pixel do alvo | não | sim | não |
| `RENDERER_CAP_SCALED_PRESENT` | o present escala o buffer para a janela (janela independente do jogo; Alt+Enter) | não | sim | não |
| `RENDERER_CAP_QUAD_PARALLAX` | `draw_sprite` faz cisalhamento e esticamento (parallax em um quad) | não | sim | não |
| `RENDERER_CAP_TRUECOLOR_SPRITES` | desenha sprites de 24/32 bits (D-049) | **não** | sim | não |
| `RENDERER_CAP_DEPTH_TARGETS` | alvos com profundidade (`depth > 16`; stages 3D, P9) | não | sim | não |
| `RENDERER_CAP_PALETTE_1D` | paleta como textura 1D nativa | — | sim | — |

`TRUECOLOR_SPRITES`, `DEPTH_TARGETS` e `PALETTE_1D` são **informativas** no P6 (nenhum código do motor as consulta ainda); existem para o P7 declarar o que o GLES faz (por exemplo, GLES sem `PALETTE_1D` guarda a paleta em 256x1 2D, e com `TRUECOLOR_SPRITES` os stages de fundo de 24/32 bits passam a ser desenhados).

## O que o P7 (GLES) precisa preencher

1. **Nova tabela** `g_rendererGles` em `render/renderer_gles.c`, ligada em `Renderer_ForMode` por um novo valor de modo.
2. **Texturas:** `tex_upload_2d` aceita 8/16/24/32 bits (premultiplicação em `Gl_Premultiply`); `tex_upload_palette` guarda 256x1 2D; `max_texture_size` vem de `GL_MAX_TEXTURE_SIZE`.
3. **Alvos:** `target_create` com textura + renderbuffer de profundidade (`DEPTH_COMPONENT16/24` OES); `depth <= 16` sem profundidade, como hoje.
4. **Sprites de 24/32 bits** (D-049): `draw_sprite` + `RENDERER_CAP_TRUECOLOR_SPRITES`.
5. **Perda de contexto:** recriar texturas/alvos; `init`/`deinit` são o ponto de entrada.
6. `capture` (readback) e `present` (`swap` por EGL via SDL) iguais em contrato.

## Pontos fora da interface (não fazem parte do P6)

- `model.c`, `bg3d.c`, `stage3d.c` (3D, P9) ainda testam `g_renderMode != RENDER_OPENGL` e chamam GL direto.
- Os caminhos específicos de GL dentro de `glrender.c`, `prim.c`, `gldetect.c` continuam chamando GL; só são alcançados pelo backend GL.
- `Gfx_SetClipRect` mantém o `SDL_SetClipRect` da superfície do alvo (é do formato do sprite, não do renderer).
- Android: `Gfx_AndroidDebugFrame` continua no `Gfx_Present` do software (`REMOVER-NO-RELEASE`, itens 1 a 3 de `05-diagnosticos-a-remover.md`).

## O que conferir no Windows (GL) depois do P6

Mudanças que não são óbvias (refatoração mecânica, comportamento pretendido idêntico):
1. `Gfx_Present` foi dividido: software em `Gfx_Present` (`gfx.c`), OpenGLScreen em `GlScreen_Present` (`renderer_gl.c`, com `Gfx_NextPow2` e o upload do buffer movidos sem mudança), cauda comum em `Gfx_PresentEnd` (usada também por `Gl_Present`).
2. A limpeza da janela depois do flip passou de `if (g_renderMode == RENDER_OPENGL)` para a operação `clear_window` (só o GL a tem).
3. `Video_OnResize`, `Video_Deinit`, `Video_SetMode` (flags `SDL_OPENGL`, tamanho da janela) e `Video_HandleFullscreenKey` usam capacidades em vez do modo.
4. Texturas: `GlTex_Upload2D(h,bpp,tex,pixels,w)` agora é chamada por `tex_upload_2d(tex,w,h,bpp,pixels)`; `GlTex_Upload1D(tex,0x100,...)` por `tex_upload_palette`.
5. Cores de brilho em `select.c`, eixo em `playerstate.c` e a cor branca de `gldetect.c` usam `NATIVE_COLORS`.

Teste sugerido no Windows: `RenderMode` OpenGL (padrão) e OpenGLScreen; título → select → luta com stage 2D e com 3D, Alt+Enter (modo janela), redimensionar a janela, captura de tela do jogo e conferir o `mugen.log` sem erros GL.
