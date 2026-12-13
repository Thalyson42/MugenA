package io.github.thalyson42.mugen

import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.KeyEvent

/**
 * P17 (D-095): the original M.U.G.E.N debug shortcuts as buttons. The list comes from the engine itself, not from memory:
 * the console's default key bindings (`con_keys` in src/console.c), `Game_DebugKeys` (Ctrl+V / S / F / D) and
 * `Game_ReadInput` (Pause, Scroll Lock = one frame, F12 screenshot) in src/gameloop.c. A shortcut is sent exactly as a
 * keyboard would: the modifiers go down, the key goes down, 120 ms later all go up (long enough for the engine, which reads
 * the keys once per tick, to see the modifier together with the key). It goes through [KeyInjector], so it shares the key
 * reference counting with the touch controls and the gamepads.
 *
 * Most of them only work with the debug keys on ([Debug] AllowDebugKeys = 1 in mugen.cfg, or the app's own switch,
 * `InputPrefs.debugForce` -> `Native.setDebugForce`); [Item.needsDebug] says which. The ids are stored in the user's
 * settings (extra touch buttons): never renumber them, only append.
 */
object DebugShortcuts {
    private const val TAG = "mugen-input"
    private const val HOLD_MS = 120L

    const val G_LIFE = 0
    const val G_ROUND = 1
    const val G_VIEW = 2
    const val G_SPEED = 3
    const val G_AI = 4
    const val G_OTHER = 5
    val GROUPS = arrayOf("Vida e poder", "Rodada e partida", "Exibição", "Velocidade e pausa", "IA e jogadores", "Console e outros")

    /** [shortcut] is the key combination as the original shows it; [command] the engine command it runs (for the log / docs). */
    class Item(
        val id: Int, val group: Int, val label: String, val short: String, val shortcut: String,
        val mods: IntArray, val key: Int, val needsDebug: Boolean, val command: String
    )

    private val CTRL = KeyEvent.KEYCODE_CTRL_LEFT
    private val ALT = KeyEvent.KEYCODE_ALT_LEFT
    private val SHIFT = KeyEvent.KEYCODE_SHIFT_LEFT
    private val NONE = IntArray(0)

    private fun mk(id: Int, g: Int, label: String, short: String, shortcut: String, mods: IntArray, key: Int, dbg: Boolean, cmd: String) =
        Item(id, g, label, short, shortcut, mods, key, dbg, cmd)

    val ITEMS: List<Item> = listOf(
        // life and power (console bindings)
        mk(0, G_LIFE, "Restaurar a vida", "Vida", "Espaço", NONE, KeyEvent.KEYCODE_SPACE, true, "lifereset"),
        mk(1, G_LIFE, "Zerar a vida do P2", "P2:0", "F1", NONE, KeyEvent.KEYCODE_F1, true, "setlife 2 0"),
        mk(2, G_LIFE, "Zerar a vida do P1", "P1:0", "Ctrl+F1", intArrayOf(CTRL), KeyEvent.KEYCODE_F1, true, "setlife 1 0"),
        mk(3, G_LIFE, "Vida 1 no P2", "P2:1", "F2", NONE, KeyEvent.KEYCODE_F2, true, "setlife 2 1"),
        mk(4, G_LIFE, "Vida 1 no P1", "P1:1", "Ctrl+F2", intArrayOf(CTRL), KeyEvent.KEYCODE_F2, true, "setlife 1 1"),
        mk(5, G_LIFE, "Poder máximo", "Pod", "F3", NONE, KeyEvent.KEYCODE_F3, true, "maxpower"),
        mk(6, G_LIFE, "Poder máximo sempre (liga/desliga)", "Pod∞", "Ctrl+Shift+F3", intArrayOf(CTRL, SHIFT), KeyEvent.KEYCODE_F3, true, "maxpowermode"),
        // round and match
        mk(7, G_ROUND, "Reiniciar a rodada", "Rnd", "F4", NONE, KeyEvent.KEYCODE_F4, true, "roundreset"),
        mk(8, G_ROUND, "Reiniciar a partida", "Mat", "Shift+F4", intArrayOf(SHIFT), KeyEvent.KEYCODE_F4, true, "matchreset"),
        mk(9, G_ROUND, "Tempo da rodada = 1", "T=1", "F5", NONE, KeyEvent.KEYCODE_F5, true, "setroundtime 1"),
        mk(10, G_ROUND, "Forçar todos em pé (estado 0)", "Pé", "Ctrl+I", intArrayOf(CTRL), KeyEvent.KEYCODE_I, false, "forcestand"),
        // display
        mk(11, G_VIEW, "Caixas de colisão", "Clsn", "Ctrl+C", intArrayOf(CTRL), KeyEvent.KEYCODE_C, true, "showclsn"),
        mk(12, G_VIEW, "Mostrar/ocultar as barras", "Barr", "Ctrl+L", intArrayOf(CTRL), KeyEvent.KEYCODE_L, true, "togglelifebars"),
        mk(13, G_VIEW, "Informações de debug (próximo jogador)", "Dbg", "Ctrl+D", intArrayOf(CTRL), KeyEvent.KEYCODE_D, false, "(Game_DebugKeys)"),
        mk(14, G_VIEW, "Limpar a área de debug", "Clip", "F8", NONE, KeyEvent.KEYCODE_F8, true, "clearclipboard"),
        mk(15, G_VIEW, "Captura de tela", "Foto", "F12", NONE, KeyEvent.KEYCODE_F12, false, "(screenshot)"),
        // speed and pause
        mk(16, G_SPEED, "Acelerar o jogo (liga/desliga)", "Acel", "Ctrl+S", intArrayOf(CTRL), KeyEvent.KEYCODE_S, true, "(speedup)"),
        mk(17, G_SPEED, "Pular quadros (alterna)", "Skip", "Ctrl+F", intArrayOf(CTRL), KeyEvent.KEYCODE_F, true, "(frame skip)"),
        mk(18, G_SPEED, "Sincronia vertical (liga/desliga)", "Sync", "Ctrl+V", intArrayOf(CTRL), KeyEvent.KEYCODE_V, true, "(vretrace)"),
        mk(19, G_SPEED, "Avançar 1 quadro (com o jogo pausado)", "+1", "Scroll Lock", NONE, KeyEvent.KEYCODE_SCROLL_LOCK, false, "(frame step)"),
        mk(20, G_SPEED, "Pausar / continuar (direto)", "II", "Pause", NONE, KeyEvent.KEYCODE_BREAK, false, "(pause)"),
        // AI and players
        mk(21, G_AI, "Modo treino (liga/desliga)", "Trn", "Ctrl+T", intArrayOf(CTRL), KeyEvent.KEYCODE_T, true, "toggletrainingmode"),
        mk(22, G_AI, "IA do jogador 1", "IA1", "Ctrl+1", intArrayOf(CTRL), KeyEvent.KEYCODE_1, true, "toggleai 1"),
        mk(23, G_AI, "IA do jogador 2", "IA2", "Ctrl+2", intArrayOf(CTRL), KeyEvent.KEYCODE_2, true, "toggleai 2"),
        mk(24, G_AI, "IA do jogador 3", "IA3", "Ctrl+3", intArrayOf(CTRL), KeyEvent.KEYCODE_3, true, "toggleai 3"),
        mk(25, G_AI, "IA do jogador 4", "IA4", "Ctrl+4", intArrayOf(CTRL), KeyEvent.KEYCODE_4, true, "toggleai 4"),
        mk(26, G_AI, "Alternar jogador 1", "Jg1", "Ctrl+Alt+1", intArrayOf(CTRL, ALT), KeyEvent.KEYCODE_1, true, "toggleplayer 1"),
        mk(27, G_AI, "Alternar jogador 2", "Jg2", "Ctrl+Alt+2", intArrayOf(CTRL, ALT), KeyEvent.KEYCODE_2, true, "toggleplayer 2"),
        mk(28, G_AI, "Alternar jogador 3", "Jg3", "Ctrl+Alt+3", intArrayOf(CTRL, ALT), KeyEvent.KEYCODE_3, true, "toggleplayer 3"),
        mk(29, G_AI, "Alternar jogador 4", "Jg4", "Ctrl+Alt+4", intArrayOf(CTRL, ALT), KeyEvent.KEYCODE_4, true, "toggleplayer 4"),
        // console
        mk(30, G_OTHER, "Console de debug (abre/fecha)", "Cons", "Ctrl+`", intArrayOf(CTRL), KeyEvent.KEYCODE_GRAVE, true, "consoletoggle")
    )

    private val table: Map<Int, Item> = ITEMS.associateBy { item -> item.id }
    private val handler = Handler(Looper.getMainLooper())

    fun byId(id: Int): Item? = table[id]

    /** Sends the shortcut like a keyboard: modifiers + key down now, everything up after [HOLD_MS]. Main thread. */
    fun fire(item: Item) {
        Log.i(TAG, "debug shortcut ${item.shortcut} (${item.command})")
        for (m in item.mods) KeyInjector.press(m)
        KeyInjector.press(item.key)
        handler.postDelayed({
            KeyInjector.release(item.key)
            for (i in item.mods.indices.reversed()) KeyInjector.release(item.mods[i])
        }, HOLD_MS)
    }

    /** Pause key (the engine pauses / unpauses a fight with it). */
    fun tapPause() = fire(table.getValue(20))
}
