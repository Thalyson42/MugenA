# MugenA · Menu, seleção e HUD de luta

## HUD de luta

Extraia a pasta inteira e abra `fight.html` no navegador. Para usar o elenco e o cenário que você montou, toque em **Ready** ao confirmar duas equipes do mesmo tamanho na seleção.

- Os botões **1×1** a **4×4** ou as teclas **1** a **4** mudam a formação. Cada uma começa com níveis de vida e de energia variados.
- No 3×3 e no 4×4, cada equipe ocupa uma fileira. Acima da vida aparecem os slots ímpares à esquerda e os pares à direita. O nome fica sob a energia.
- Toque no retrato para tirar 20 pontos de vida. As rachaduras aumentam até o vidro da vida se soltar em cacos no K.O. O retrato fica em preto e branco. Toque novamente para restaurar a vida e a cor.
- Toque na energia para carregar meio nível. Ao atingir três níveis, mais um toque esvazia o medidor. A energia permanece intacta no K.O.
- **Demonstração** ou **D** mostra o dano gradual e a quebra. **Reiniciar** ou **R** restaura todos os lutadores com vida cheia e energia vazia.
- **Cenário** percorre as quatro arenas. **Pausar** ou **P** congela a animação e o cronômetro de 99 segundos. Use Esc para voltar à seleção.
- Com a redução de movimento do sistema ativa, as fissuras aparecem e o vidro some no K.O. sem lançar cacos.

## Menu e seleção

Abra `selecao.html` em um navegador moderno com a pasta inteira extraída. Use a tela na horizontal. Para começar pelo menu, abra `index.html` e confirme o modo destacado com Enter ou com um toque. Arcade e Versus abrem em 1×1 e os modos de equipe em 2×2.

Na confirmação, a roleta acelera na vertical e sai pela direita, revelando o anel vazado que sustenta as opções. O espelho treme e racha enquanto a câmera se aproxima. A luz cresce nas fissuras. Os cacos explodem em todas as direções. Um deles vem girando até cobrir a tela durante a troca. Com a redução de movimento ativa no dispositivo, a seleção abre diretamente. **Options** e **Exit** ainda estão sem destino na prévia.

### Controles da seleção

- Toque nos números do canto superior direito para alternar de um a quatro lutadores em cada lado. A prévia começa com exemplos em todas as posições.
- Toque em um rosto na grade e depois em **Lock In**. Um segundo toque no mesmo rosto também confirma. A seleção passa de cima para baixo, primeiro em P1 e depois em P2.
- Para editar uma posição específica, toque no retrato lateral. A borda dourada ou azul indica o caco ativo.
- Toque nas setas do cenário para percorrer as quatro arenas. Depois do último lutador, confirme o cenário para ver **Ready**.
- **Back** desfaz uma etapa. O logotipo retorna ao menu. **Reset** restaura os lutadores de exemplo e o primeiro cenário.
- Pelo teclado, use as setas para navegar, Enter para confirmar, 1 e 2 para alternar o lado e Esc para voltar.

## Escopo da prévia

Os 16 lutadores e as quatro arenas são ilustrações originais de demonstração. Os sprites mostram poses de ação estáticas. Os reflexos e os quadrinhos de fundo têm movimento. O HUD simula alterações de vida, energia e tempo. A prévia não inicia uma partida nem lê o elenco instalado no Android.

Na seleção, os parâmetros `?p1=3&p2=4` e `?times=4` permitem abrir diretamente uma formação assimétrica ou simétrica. Os três arquivos WebP da seleção são pranchas de imagens. Os recortes estão em `elenco.js`, o desenho do vidro e da tipografia em `vidro.js`. A película e os reflexos comuns às três telas ficam em `reflexos.js`. A animação da quebra fica em `transicao.js`. Os quadrinhos de fundo e o logo são compartilhados com o menu.
