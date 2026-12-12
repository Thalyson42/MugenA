# Screenpack Espelho

Os recursos prontos ficam em `data/MugenA`. Consulte o LEIA-ME.txt dessa pasta
para instalar o pacote ou escolher outra grade.

Para gerar o ZIP na raiz do repositório, execute
`python3 tools/screenpack/archive.py MugenA-Screenpack.zip`.
O comando exige somente a biblioteca padrão do Python.

Para refazer a arte, use `python3 tools/screenpack/pack.py` com Chromium,
Playwright, NumPy e Pillow disponíveis. Ele usa o material de
`docs/motif/menu-espelho` para gerar system.sff, glass.sff e system.snd.
Os arquivos hud-v2 são gerados separadamente por `tools/glass-hud/pack.py`.

Os DEF de cada grade compartilham os mesmos SFF. Em Title Info,
`menu.preview.priority = 1` dá preferência aos sprites em relação à
mídia externa. `menu.transition.spin` controla o giro inicial em ticks e
`menu.transition.time` controla a duração da animação de saída após o giro.
A opção `mugena.glasshud = 1` em Files do fight.def usa o próprio SFF
de luta e o layout hud-v2.def da mesma pasta. A referência de tamanho
dos retratos em Info é expressa em unidades de personagem com largura 320.
