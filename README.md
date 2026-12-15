# MugenA

Port para **Android** do [mugen-unleashed](docs/ANALYSIS.md), uma reconstrução em C do motor
M.U.G.E.N 1.1 Beta 1 (`mugen.exe` 1.1.0 Beta 1 P1, de 2013-08-11, Elecbyte), feita a partir do
executável original. O mesmo código também gera o `mugen.exe` para Windows.

Este repositório **não contém nenhum dado do jogo nem arquivo da Elecbyte**. Para jogar você precisa
da sua própria cópia do M.U.G.E.N 1.1 Beta 1 (personagens, cenários, `data/`, `font/`, `sound/`).

## O que é

- **Motor completo.** Todas as funções do jogo estão em C. Lua 5.1.4, libpng 1.2.38, GLEW 1.5.4 e
  minizip 0.15 são compilados dos fontes originais, nas mesmas versões.
- **Comportamento fiel ao original**, inclusive os bugs. Correções e recursos novos ficam para depois
  e são marcados no código.
- **Android nativo, arm64-v8a**, sem emulação. Dispositivo de referência: Samsung SM-A065M
  (Mali-G52 MC2), onde as lutas rodam a ~60 fps.
- **Três renderers:** software (padrão), OpenGL ES e Vulkan (com fallback automático para o GLES).
- **Áudio** (SFX, BGM em MP3 e Ogg com loop), **toque**, **gamepad Bluetooth** e **teclado**.

Não suportado no Android: música MIDI/MOD e cenários 3D (os modelos carregam, mas não são desenhados;
não causam travamento).

## Como usar (Android)

Requisitos: Android 7.0 (API 24) ou mais novo, aparelho arm64.

1. **Instale o APK.** Baixe `MugenA-<versão>.apk` na aba **Releases** do repositório e abra o arquivo
   (permita "instalar apps desconhecidos" se o Android pedir).
2. **Coloque o seu M.U.G.E.N no armazenamento do aparelho**, como uma pasta comum (por exemplo
   `Download/mugen` ou `Documents/mugen`). Deve conter `data`, `chars`, `stages`, `sound` e `font`,
   com `data/mugen.cfg` e `data/system.def`. O app **não copia** o jogo: roda direto nessa pasta.
3. **Abra o MugenA** e toque em **Escolher pasta do M.U.G.E.N**; selecione a pasta do jogo.
4. **Permita o acesso a todos os arquivos** quando o Android abrir a tela de permissão (o motor
   lê e grava na pasta pelo caminho normal de arquivo).
5. Toque em **Jogar**. Nas próximas vezes o app entra direto no jogo.

`mugen.log`, `data/mugen.cfg` e `data/save/` ficam na própria pasta do jogo. Para trocar de pasta,
volte à tela inicial.

### Prévias do menu, seleção e HUD

O [guia de configuração do motif](docs/android-port/08-motif.md) traz exemplos de prévias, variações na seleção, vozes, contagem regressiva, layouts por tamanho de equipe e energia individual no Simul.

No Android, o menu inicial pode reproduzir um MP4 em loop e sem som atrás das opções do motif. Coloque os clipes em `data/title-ring/` na pasta de jogo escolhida no launcher. Por exemplo, `data/title-ring/arcade.mp4` toca ao selecionar **Arcade**. Também é possível usar uma imagem PNG, WebP, JPG ou JPEG com o mesmo nome base. Sem mídia externa, o motor usa a arte configurada para a opção ou o fundo do motif. Para trocar um vídeo, saia do menu e volte.

Os nomes aceitos são `arcade.mp4`, `versus.mp4`, `team-arcade.mp4`, `team-versus.mp4`, `team-coop.mp4`, `survival.mp4`, `survival-coop.mp4`, `training.mp4`, `watch.mp4`, `options.mp4` e `exit.mp4`. Prefira H.264 SDR, YUV 4:2:0 de 8 bits para compatibilidade com os decodificadores Android.

### Telas do app

| Botão | Para quê |
|---|---|
| **Jogar** | inicia o motor (só habilita com uma pasta de jogo válida) |
| **Escolher pasta do M.U.G.E.N** | aponta a pasta do jogo |
| **Controles** | tamanho e opacidade dos botões na tela, botões extras e macros, botão de P1/P2, editar o layout (arrastar grupos) e restaurar o padrão; teclas e gamepad |
| **Vídeo** | escolhe o renderer (`System`, `GLES`, `Vulkan`) e a resolução interna do jogo (960x540, 1280x720, 1600x900); grava em `data/mugen.cfg` sem mexer no resto do arquivo |

A resolução é **interna**: a imagem é esticada para a tela inteira. Ela muda a nitidez e o custo de
desenho, não o tamanho na tela. Se o Vulkan não estiver disponível, o app cai para o GLES e depois para
o software.

### Controles

- **Toque:** direcional e botões na tela; layout editável. Fica sempre visível ao abrir.
- **Gamepad Bluetooth/USB:** o primeiro controle que enviar entrada é o P1, o segundo é o P2; conectar e
  desconectar com o jogo aberto funciona. Direcional, hat e analógico esquerdo.
- **Teclado:** segue as teclas de `[P1 Keys]`/`[P2 Keys]` do `mugen.cfg`; remapear na tela de teclas do
  motor vale também para o toque e o gamepad.

### Segundo plano

Home, tela apagada e outro app por cima pausam o jogo e o som e retomam de onde parou, sem correr quadros.

## Problemas comuns

- **"Jogar" desabilitado:** a pasta não é um M.U.G.E.N válido. A tela inicial diz o que falta.
- **Pasta recusada:** o seletor do Android 11+ não deixa escolher a raiz do armazenamento nem a pasta
  `Download` inteira; escolha a subpasta do M.U.G.E.N. Pastas de nuvem e de outros provedores não funcionam.
- **Tela de permissão:** sem o acesso a todos os arquivos o motor não lê a pasta.
- **Um `mugen.cfg` do Windows** com `RenderMode = OpenGL` ou `DirectX` funciona: no Android vira `System`.
- **Quer reportar um erro:** mande o `mugen.log` da pasta do jogo e, se possível, o `adb logcat` da hora.

## Para outros aparelhos: APK de diagnóstico

Existe um segundo APK, **MugenA (diag)**, com verificadores (cães de guarda, medidor de desempenho, tela
**Diagnóstico**, camada de validação do Vulkan). Ele tem outro nome de pacote (`...mugen.diag`) e instala
ao lado do app normal. Fica na pré-release **android-diag** e só é gerado à mão (veja abaixo). Serve para
testar em aparelhos diferentes e mandar um relatório: na tela **Diagnóstico**, **Compartilhar relatório de teste**. O roteiro está em
[`docs/android-port/QA-CHECKLIST.md`](docs/android-port/QA-CHECKLIST.md).

## Como fazer sua própria build (fork)

Não é preciso instalar nada no computador: o GitHub Actions compila.

1. **Faça um fork** e, na aba **Actions** do fork, clique em "I understand my workflows, go ahead and enable them".
2. **APK de teste (sem segredos).** Dê push numa branch `android/...` (ou `main`). O workflow **Android**
   gera o artifact `MugenA`. Esse APK é assinado com a chave de debug **pública** do repositório
   (`android/debug.keystore`): serve para testar, **não para distribuir**.
3. **APK de diagnóstico.** Crie uma tag `diag-1` (Releases, Draft a new release, tag nova, escolha a branch).
   O workflow **Android diagnostic APK** roda naquele commit e publica a pré-release `android-diag`.
4. **APK de release com a sua chave.** Gere um keystore seu (uma vez, guarde-o em lugar seguro: perdê-lo
   impede de atualizar o app):

   ```sh
   keytool -genkeypair -v -keystore mugena-release.jks -alias mugena \
     -keyalg RSA -keysize 4096 -validity 10000
   base64 -w0 mugena-release.jks > mugena-release.b64
   ```

   No fork, em **Settings, Secrets and variables, Actions**, crie os segredos
   `ANDROID_KEYSTORE_BASE64` (o conteúdo de `mugena-release.b64`), `ANDROID_KEYSTORE_PASSWORD`,
   `ANDROID_KEY_ALIAS` (`mugena`) e `ANDROID_KEY_PASSWORD`. Depois rode o workflow **Android release**
   (Run workflow, informe a versão) ou crie uma tag `android-v0.1.0`. O APK assinado sai na aba Releases.
   Se você tiver o `gh`: `gh workflow run "Android release" -f version=0.1.0`.

   Nunca coloque o `.jks` nem as senhas no repositório. Se as variáveis `MUGEN_RELEASE_*` do build não
   existirem, o Gradle volta sozinho para a chave de debug.

Quem redistribuir o APK precisa cumprir as licenças das bibliotecas incluídas (SDL, sdl12-compat,
FreeType, mpg123, libvorbis e outras); veja `third_party/README.md`.

### Compilar no computador

Android: JDK 17, Android SDK com NDK r27 (`27.2.12479018`) e CMake 3.22.1. Em `android/`:

```sh
./gradlew assembleRelease                  # APK sem diagnósticos
./gradlew assembleRelease -PmugenDiag=1    # APK de diagnóstico
```

O APK sai em `android/app/build/outputs/apk/release/`.

## Windows (x86)

O mesmo código gera o `mugen.exe` original reconstruído. O GitHub Actions compila a cada push em `main`
(artifact `mugen-unleashed-x86`; releases com tag `v1.1b1`). Para compilar: Windows com Visual Studio
2022 (ferramentas x86) e, opcional, Python 3 com `pefile` para pegar o ícone do seu `mugen.exe`:

```bat
tools\msvc_env.bat cmake --preset x86-release
tools\msvc_env.bat cmake --build --preset x86-release
```

O executável fica em `build\<preset>\mugen.exe`. Copie-o para a pasta do M.U.G.E.N 1.1 Beta 1 (com outro
nome, para manter o original) e rode de lá; ele usa a pasta `Elecbyte.MUGEN.libs` do jogo.

O branch também traz cenários 3D compatíveis com os do Ikemen GO (glTF 2.0) no Windows com OpenGL; a
documentação está em [`docs/3D-STAGES.md`](docs/3D-STAGES.md).

## Estrutura

```
src/            o motor, um .c por módulo do original (docs/ANALYSIS.md)
  platform/     camada de plataforma do Android: tempo, arquivos, log, erros, medidores
  render/       renderers: software, GLES e Vulkan (docs/android-port/render-api.md)
android/        projeto Gradle/Kotlin: telas do app, SDL2, entrada, assinatura
cmake/          scripts de build (MugenAndroid.cmake)
third_party/    Lua, libpng, SDL2, sdl12-compat, FreeType, mpg123, libvorbis e outras
tests/          testes de host da camada de plataforma
docs/           notas sobre o binário original e o diário do port (docs/android-port/)
.github/workflows/  Android, Android diagnostic APK, Android release, Build (Windows)
```

O diário do port, as decisões (D-001 em diante) e o estado de cada fase estão em
[`docs/android-port/README.md`](docs/android-port/README.md).

## Legal

M.U.G.E.N é marca da Elecbyte. O motor original é © 1999-2013 Elecbyte. O código de `src/` foi
reconstruído a partir do binário para preservação e estudo. Este projeto não é afiliado nem endossado
pela Elecbyte, e nenhuma licença é concedida além do que a lei permite. As bibliotecas de `third_party/`
seguem as próprias licenças (`third_party/README.md`).
