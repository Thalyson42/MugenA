# Beat 'em up: formato de conteúdo (v0, em construção)

Este arquivo descreve o que o motor **já lê**. O plano completo está em [PLAN.md](PLAN.md). Cada etapa acrescenta aqui os
arquivos que passa a ler. Versão do formato: `beuversion = 1`.

Estado: etapa 0. Só o `pack.def` é lido e validado. `level.def`, inimigos, itens e HUD ainda não são interpretados: o validador
só confere se os arquivos citados existem.

## Sintaxe comum

Igual à dos `.def` do MUGEN: grupos `[Nome]`, linhas `chave = valor`, comentários com `;`, valores opcionais entre aspas.
Nomes de grupos e de chaves ignoram maiúsculas. Uma chave pode se repetir quando o formato permite (`spawn = ...`).
Codificação UTF-8, com ou sem BOM. Linhas com mais de 1023 caracteres são cortadas.

Todos os caminhos são **relativos** e usam `/`. Caminho absoluto, letra de unidade, `\` e `..` são recusados (um pacote não
pode ler fora da pasta do jogo).

## Onde ficam os pacotes

```
<pasta do jogo>/beatemup/<nome do pacote>/pack.def
```

Cada subpasta de `beatemup/` com um `pack.def` é um pacote. A lista é ordenada pelo nome da pasta.

## `pack.def`

```ini
[Info]
name = "Meu Pacote"        ; obrigatório
author = "Fulano"
version = 1.0
mugenversion = 1.1
beuversion = 1             ; versão do formato; sem ela vale 1 (com aviso). Maior que a do app = erro

[Players]                  ; ao menos um herói
hero1, stage=stages/rua.def
kfm
chars/kfm/kfm.def

[Levels]                   ; ao menos uma fase, numeradas de 1 sem falhas
1 = levels/1/level.def
2 = levels/2/level.def
cinematic.intro = cinematics/intro.def

[Rules]                    ; tudo opcional
lives = 3                  ; 1 a 99
continues = 3              ; 0 a 99
friendlyfire = 0           ; 0 ou 1
dropin = 1                 ; 0 ou 1
maxenemies = 8             ; 1 a 32, inimigos vivos ao mesmo tempo
life.mul = 100             ; 10 a 1000, porcentagem da vida dos inimigos

[Hud]
def = hud/hud.def          ; opcional; sem ele vale o HUD do fight.def
```

Limites: 32 heróis, 99 fases, 16 cinemáticas por pacote.

### Como as referências são resolvidas

| Tipo | Ordem de busca |
| --- | --- |
| Herói por nome (`kfm`) | `<pacote>/players/kfm/kfm.def`, `<pacote>/players/kfm.def`, `chars/kfm/kfm.def`, `chars/kfm.def` |
| Herói por caminho (`...def`) | `<pacote>/<caminho>`, `<pasta do jogo>/<caminho>` |
| Stage (`stage=`) | `<pacote>/<ref>`, `<pacote>/stages/<ref>`, `stages/<ref>`, `<pasta do jogo>/<ref>`. `default` não é conferido |
| Fases, cinemáticas, HUD | `<pacote>/<ref>`, `<pasta do jogo>/<ref>` |

Personagens em `.zip` ainda não são procurados.

### Mensagens de erro e aviso

Formato: `arquivo:linha: erro|aviso: texto`. Erros impedem o pacote de ser usado. Avisos não, mas costumam ser erro de
digitação: o validador sugere o nome certo ("quis dizer lives?").

## Validador

Programa de linha de comando (`tools/beu/beu_validate.c`), feito para rodar no PC antes de copiar o pacote para o celular. Usa
o mesmo código do jogo.

```
cmake -S tests/beu -B build/beu-tests -G Ninja && cmake --build build/beu-tests
build/beu-tests/beu_validate <pasta do jogo>                 # todos os pacotes
build/beu-tests/beu_validate <pasta do jogo> <pasta do pacote>
```

Sai com código 1 se houver erro. O jogo ainda não lê pacotes: isso entra na etapa 5 (fluxo e menus), com a leitura de arquivos
pelo motor no lugar do `stdio` do validador.

## Código

| Arquivo | Função |
| --- | --- |
| `src/beu/beu.[ch]` | Chave do modo (`Beu_IsActive`). Os ganchos no motor só agem com ela ligada. |
| `src/beu/beu_diag.[ch]` | Lista de erros e avisos com arquivo e linha. |
| `src/beu/beu_ini.[ch]` | Leitor de INI com número de linha, números estritos e sugestão de nomes. |
| `src/beu/beu_fs.h`, `beu_fs_stdio.c` | Acesso a arquivos por interface (o jogo terá a sua; o validador e os testes usam `stdio`). |
| `src/beu/beu_pack.[ch]` | `pack.def`: leitura, resolução de referências, validação e varredura. |
| `src/select.h` | `GAME_MODE_BEATEMUP = 9`. Ainda sem título na tela de seleção (a tabela `mode_titles` não o cobre). |

Testes: `tests/beu/test_beu.c` (`beu_tests`).
