# MugenA · Seleção do espelho quebrado

Abra `selecao.html` em um navegador moderno com a pasta inteira extraída. Use a tela na horizontal. Para começar pelo menu, abra `index.html` e confirme o modo destacado com Enter ou com um toque. Arcade e Versus abrem em 1×1 e os modos de equipe em 2×2.

Na confirmação, a roleta acelera na vertical e sai pela direita, revelando o anel vazado que sustenta as opções. O espelho treme e racha enquanto a câmera se aproxima. A luz cresce nas fissuras. Os cacos explodem em todas as direções. Um deles vem girando até cobrir a tela durante a troca. Com a redução de movimento ativa no dispositivo, a seleção abre diretamente. **Options** e **Exit** ainda estão sem destino na prévia.

## Como testar

- Toque nos números do canto superior direito para alternar de um a quatro lutadores em cada lado. A prévia começa com exemplos em todas as posições.
- Toque em um rosto na grade e depois em **Lock In**. Um segundo toque no mesmo rosto também confirma. A seleção passa de cima para baixo, primeiro em P1 e depois em P2.
- Para editar uma posição específica, toque no retrato lateral. A borda dourada ou azul indica o caco ativo.
- Toque nas setas do cenário para percorrer as quatro arenas. Depois do último lutador, confirme o cenário para ver **Ready**.
- **Back** desfaz uma etapa. O logotipo retorna ao menu. **Reset** restaura os lutadores de exemplo e o primeiro cenário.
- Pelo teclado, use as setas para navegar, Enter para confirmar, 1 e 2 para alternar o lado e Esc para voltar.

## Escopo da prévia

Os 16 lutadores e as quatro arenas são ilustrações originais de demonstração. Os sprites mostram poses de ação estáticas. Os reflexos e os quadrinhos de fundo têm movimento. A prévia termina na confirmação e não inicia uma partida nem lê o elenco instalado no Android.

Os parâmetros `?p1=3&p2=4` e `?times=4` permitem abrir diretamente uma formação assimétrica ou simétrica. Os três arquivos WebP da seleção são pranchas de imagens. Os recortes estão em `selecao.js`, o desenho do vidro e da tipografia em `vidro.js`. A película e os reflexos comuns às duas telas ficam em `reflexos.js`. A animação da quebra fica em `transicao.js`. Os quadrinhos de fundo e o logo são compartilhados com o menu.
