# MugenA

MugenA é um **port nativo do M.U.G.E.N 1.1 Beta 1 para Android**, ainda em desenvolvimento. O motor foi reconstruído em C a partir do executável original e roda no celular sem emulador de Windows.

## Como instalar e jogar

Você precisa de um aparelho **ARM64** com **Android 7.0 ou mais recente** e de uma **cópia extraída do M.U.G.E.N 1.1 Beta 1 (1.1b)**. O APK traz o motor e o screenpack Espelho. Use os arquivos da sua cópia do M.U.G.E.N para jogar.

1. Baixe o APK mais recente na aba [Releases](https://github.com/Thalyson42/MugenA/releases/latest) e abra o arquivo no aparelho. Se o Android pedir, permita a instalação pela fonte que você usou para abrir o APK.
2. Copie a pasta extraída do M.U.G.E.N para o armazenamento local do celular, como `Download/Mugen`. A pasta precisa conter `data/`, `chars/`, `stages/`, `sound/` e `font/`. Mantenha os arquivos originais de `data/`, incluindo `mugen.cfg`, `system.def`, `select.def`, `fightfx.sff`, `fightfx.air` e `common.snd`.
3. Abra o MugenA, toque em **Escolher pasta do M.U.G.E.N** e selecione a pasta que contém essas subpastas. Conceda acesso aos arquivos quando o Android pedir. Se o seletor bloquear a pasta `Download`, abra a subpasta `Mugen` e selecione-a.
4. Aguarde a preparação do Espelho e toque em **Jogar** quando o botão aparecer. O motor usa a pasta selecionada para carregar personagens, cenários e configurações. Na primeira configuração, o app instala o Espelho dentro de `data/` e aponta o `mugen.cfg` para ele.

Para trocar a pasta, use **Options → System → Choose Game Folder**. Para investigar erros, procure o `mugen.log` na pasta do jogo.

## O que o MugenA acrescenta ao 1.1b

- **Controles no Android** com suporte a toque, gamepad Bluetooth ou USB e teclado. Edite botões e macros, salve layouts de toque e configure atalhos de depuração.
- **Screenpack Espelho** com menu animado, seleção de personagens em cacos de vidro, prévia da cor do lutador, telas de loading e vitória, menus de configuração, pausa e treino, e HUD de vidro com efeitos de dano.
- **Simul até 4 contra 4** com HUDs para os diferentes tamanhos de equipe. A seleção oferece paginação para elencos grandes.
- **Vídeo** com renderização por software, OpenGL ES ou Vulkan, formatos Original, Fit Device, Smart Fit, 4:3, 16:9 e Stretch, e resolução interna de até 1080p. O resultado do Smart Fit depende de como o cenário foi construído.
- **Partidas online 1 contra 1** pela rede local ou, em builds com Epic Online Services (EOS), pela internet com código de sala. Inclui rollback, seleção de personagens e cenário, revanche e atraso de entrada automático ou manual via EOS.

## Como jogar online

Use a mesma versão do app e os mesmos arquivos dos lutadores, do cenário e das regras compartilhadas nos dois aparelhos. Para uma partida pela internet, abra **Online → Internet → Host Match**, escolha o atraso de entrada e crie a sala. O outro jogador entra em **Join by Code** com o código de oito dígitos. Para jogar na mesma rede, use **Online → Local Network** e compartilhe o IP do host. Veja o [guia do online](docs/online/README.md).

## Desenvolvimento e compilação

O projeto segue em desenvolvimento. A compatibilidade varia conforme o aparelho, o renderizador e o conteúdo instalado. Use a aba [Issues](https://github.com/Thalyson42/MugenA/issues) para relatar problemas e inclua o modelo do celular, a versão do app e o trecho relevante do `mugen.log`.

- [Diário do port Android](docs/android-port/README.md)
- [Configuração do screenpack Espelho](docs/android-port/08-motif.md)
- [Análise e reconstrução do motor](docs/ANALYSIS.md)
- [Licenças e avisos de terceiros](THIRD-PARTY-NOTICES.md)

### Como fazer sua própria build

No seu fork, habilite o GitHub Actions. O workflow **Android** gera um APK de teste. Para publicar um APK assinado, configure `ANDROID_KEYSTORE_BASE64`, `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` e `ANDROID_KEY_PASSWORD` nos secrets do repositório e execute **Android release** com a versão desejada. Guarde a chave de assinatura para conseguir atualizar instalações anteriores.

Para incluir o EOS, configure os secrets indicados no [guia do SDK](docs/online/README.md#compilar-com-o-sdk-android-12013) e marque **eos** ao executar **Android release**. Uma tag como `android-v0.2.0-eos` também aciona o release com EOS a partir do commit marcado.

## Mugen Char Pickup

Adiciona personagens ao `select.def` sem digitar cada entrada à mão. [Thalyson42/Mugen-Char-Pickup](https://github.com/Thalyson42/Mugen-Char-PickUp)

## Direitos autorais e notificações DMCA

M.U.G.E.N e o motor original pertencem à Elecbyte (© 1999–2013). MugenA é um projeto independente, sem afiliação ou endosso da Elecbyte. Os direitos sobre personagens, cenários, imagens, músicas, fontes e outros materiais de terceiros pertencem aos respectivos titulares. Distribua somente conteúdo que você tenha autorização para compartilhar. Bibliotecas e serviços de terceiros seguem suas próprias licenças e termos. [Avisos de terceiros](THIRD-PARTY-NOTICES.md) · [Licença do EOS SDK](https://onlineservices.epicgames.com/licensing)

Se você é titular de direitos autorais ou representante autorizado e identificou material infrator no repositório ou em um APK publicado, envie a notificação pelo canal DMCA do GitHub. Identifique a obra protegida, a URL exata do material e, para um APK, a versão e o caminho do arquivo afetado. Inclua os dados de contato, as declarações e a assinatura exigidas pelo formulário. Use o próprio formulário para enviar dados pessoais. [Formulário DMCA do GitHub](https://support.github.com/contact/dmca)
