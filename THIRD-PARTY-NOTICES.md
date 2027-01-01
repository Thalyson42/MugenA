# Avisos de terceiros / Third-party notices (MugenA, Android)

MugenA é uma reconstrução em C do motor M.U.G.E.N 1.1 Beta 1 e **não é afiliado nem endossado pela Elecbyte**.
M.U.G.E.N é marca da Elecbyte. O app inclui o screenpack Espelho. Os arquivos do jogo-base vêm da cópia do usuário. O fundo estático do editor de toque foi composto a partir dos sprites do cenário “Training Room 720”, creditado à Elecbyte.

O APK inclui as bibliotecas abaixo. Cada uma segue a própria licença; o texto completo de cada licença está
na tela **Sobre** do app e nos arquivos indicados do repositório. O código-fonte das bibliotecas da tabela mantidas no repositório, nas versões do APK, e os patches marcados `MUGEN-ANDROID` / `MUGEN-UNLEASHED` estão no repositório
<https://github.com/Thalyson42/MugenA> (pasta `third_party/` e `README-mugen.md` de cada biblioteca).
Não é aconselhamento jurídico.

| Biblioteca | Versão | Licença | Arquivo da licença | Como entra no APK |
|---|---|---|---|---|
| SDL2 | 2.32.10 | zlib | `third_party/SDL2/LICENSE.txt` | `libSDL2.so` (com a parte Java) |
| sdl12-compat | commit e5fdbd3 | zlib | `third_party/sdl12-compat/LICENSE.txt` | `libSDL.so`, com patches marcados |
| SDL_mixer (ramo SDL-1.2) | commit 1640765 | zlib | `third_party/SDL_mixer/COPYING` | estática em `libmugen.so` |
| SDL_ttf | 2.0.11 | zlib | `third_party/SDL_ttf/COPYING` | estática em `libmugen.so`, com 1 patch |
| SDL_gfx (só o rotozoomer) | 2.0.28 | zlib | `third_party/SDL_gfx/LICENSE` | estática em `libmugen.so` |
| FreeType | 2.14.3 | FreeType License (FTL) | `third_party/freetype/FTL.TXT` | estática em `libmugen.so` |
| mpg123 (decodificador) | 1.33.7 | **LGPL 2.1** | `third_party/mpg123/LICENSE` | **biblioteca dinâmica separada** `libmpg123.so` |
| libogg | 1.3.6 | BSD de 3 cláusulas | `third_party/libogg/COPYING` | estática em `libmugen.so` |
| libvorbis (decodificador) | 1.3.7 | BSD de 3 cláusulas | `third_party/libvorbis/COPYING` | estática em `libmugen.so` |
| libresample | 0.1.5 | BSD de 3 cláusulas (escolhida entre BSD e LGPL) | `third_party/libresample/LICENSE-BSD.txt` | estática em `libmugen.so` |
| Lua | 5.1.4 | MIT | `third_party/lua-5.1.4/COPYRIGHT` | estática em `libmugen.so` |
| libpng | 1.2.38 | licença libpng | `third_party/libpng-1.2.38/LICENSE` | estática em `libmugen.so` |
| GLEW | 1.5.4 | BSD modificada / MIT | `third_party/glew-1.5.4/LICENSE.txt` | estática em `libmugen.so` |
| minizip (unzip) | 0.15 | zlib | `third_party/minizip-0.15/unzip.h` (cabeçalho) | estática em `libmugen.so` |
| cgltf | 1.14 | MIT | `third_party/cgltf-1.14/LICENSE` | estática em `libmugen.so` |
| stb_image | 2.30 | domínio público ou MIT | fim de `third_party/stb/stb_image.h` | estática em `libmugen.so` |
| zlib | do sistema (NDK) | zlib | — | `libz.so` do Android, não vai no APK |

## Epic Online Services

Os APKs com modo Internet incluem o Epic Online Services SDK para Android, da Epic Games. Esse SDK segue a [licença do EOS](https://onlineservices.epicgames.com/licensing). As partidas em rede local usam o transporte do MugenA.

## FreeType

Portions of this software are copyright © 2026 The FreeType Project (www.freetype.org). All rights reserved.

## mpg123 (LGPL 2.1): como trocar a biblioteca

`libmpg123.so` é uma biblioteca dinâmica separada, carregada em tempo de execução. Quem quiser usar uma versão
modificada do mpg123 pode recompilar o APK a partir deste repositório (ver "Como fazer sua própria build" no
`README.md`) com `third_party/mpg123` alterado. A fonte exata desta versão está em `third_party/mpg123`.
Copyright © 1995-2020 Michael Hipp e outros; software livre sob a LGPL v2.1.

## Cópia de licenças no app

O texto completo das licenças acima é gerado no build (`generateLicenses` em `android/app/build.gradle.kts`) a partir
deste arquivo e dos arquivos de licença indicados, e é mostrado em **Sobre**.
