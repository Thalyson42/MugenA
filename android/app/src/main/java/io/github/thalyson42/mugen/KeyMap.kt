package io.github.thalyson42.mugen

import android.util.Log
import android.view.KeyEvent
import java.io.File

/** The 12 logical inputs of one player, in the order the touch overlay, the gamepad and [KeyMap] use. */
object Act {
    const val UP = 0
    const val DOWN = 1
    const val LEFT = 2
    const val RIGHT = 3
    const val A = 4
    const val B = 5
    const val C = 6
    const val X = 7
    const val Y = 8
    const val Z = 9
    const val START = 10
    const val ESC = 11
    const val COUNT = 12
    val NAMES = arrayOf("Up", "Down", "Left", "Right", "A", "B", "C", "X", "Y", "Z", "Start", "Esc")
}

/**
 * P10 (D-040): which Android key code each logical input of each player has to send so that the ENGINE sees the key its
 * `data/mugen.cfg` ([P1 Keys] / [P2 Keys], SDL 1.2 key codes) asks for. The overlay and the gamepad inject keys through
 * `SDLActivity.onNativeKeyDown/Up`, which SDL2 turns back into SDL 1.2 key events; this table is the reverse of that path.
 * The file is read again when it changes (the engine rewrites it after its own key configuration screen).
 * Without a readable [P1 Keys] group the defaults of the original (and of P10-min) apply; a missing [P2 Keys] means
 * "unassigned" (-1), exactly as the engine treats it (KEY_NONE).
 */
object KeyMap {
    private const val TAG = "mugen-input"

    /** keys[player][Act.*] = Android key code, or -1 when the player has no key for it. */
    @Volatile
    var keys: Array<IntArray> = arrayOf(defaultP1(), IntArray(Act.COUNT) { -1 })
        private set

    /** One line per player for the settings screen. */
    @Volatile
    var description: String = "mugen.cfg not read yet"
        private set

    private var cfgFile: File? = null
    private var cfgStamp = -1L

    private fun defaultP1() = intArrayOf(
        KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT,
        KeyEvent.KEYCODE_COMMA, KeyEvent.KEYCODE_PERIOD, KeyEvent.KEYCODE_SLASH,
        KeyEvent.KEYCODE_L, KeyEvent.KEYCODE_SEMICOLON, KeyEvent.KEYCODE_APOSTROPHE,
        KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_ESCAPE
    )

    /** SDL 1.2 key symbol (as written in mugen.cfg) -> Android key code, or -1. */
    fun sdlToAndroid(sym: Int): Int = when (sym) {
        in 97..122 -> KeyEvent.KEYCODE_A + (sym - 97)
        in 65..90 -> KeyEvent.KEYCODE_A + (sym - 65)
        in 48..57 -> KeyEvent.KEYCODE_0 + (sym - 48)
        32 -> KeyEvent.KEYCODE_SPACE
        13 -> KeyEvent.KEYCODE_ENTER
        27 -> KeyEvent.KEYCODE_ESCAPE
        9 -> KeyEvent.KEYCODE_TAB
        8 -> KeyEvent.KEYCODE_DEL
        127 -> KeyEvent.KEYCODE_FORWARD_DEL
        44 -> KeyEvent.KEYCODE_COMMA
        46 -> KeyEvent.KEYCODE_PERIOD
        47 -> KeyEvent.KEYCODE_SLASH
        59 -> KeyEvent.KEYCODE_SEMICOLON
        39 -> KeyEvent.KEYCODE_APOSTROPHE
        45 -> KeyEvent.KEYCODE_MINUS
        61 -> KeyEvent.KEYCODE_EQUALS
        91 -> KeyEvent.KEYCODE_LEFT_BRACKET
        93 -> KeyEvent.KEYCODE_RIGHT_BRACKET
        92 -> KeyEvent.KEYCODE_BACKSLASH
        96 -> KeyEvent.KEYCODE_GRAVE
        273 -> KeyEvent.KEYCODE_DPAD_UP
        274 -> KeyEvent.KEYCODE_DPAD_DOWN
        275 -> KeyEvent.KEYCODE_DPAD_RIGHT
        276 -> KeyEvent.KEYCODE_DPAD_LEFT
        277 -> KeyEvent.KEYCODE_INSERT
        278 -> KeyEvent.KEYCODE_MOVE_HOME
        279 -> KeyEvent.KEYCODE_MOVE_END
        280 -> KeyEvent.KEYCODE_PAGE_UP
        281 -> KeyEvent.KEYCODE_PAGE_DOWN
        in 256..265 -> KeyEvent.KEYCODE_NUMPAD_0 + (sym - 256)
        266 -> KeyEvent.KEYCODE_NUMPAD_DOT
        267 -> KeyEvent.KEYCODE_NUMPAD_DIVIDE
        268 -> KeyEvent.KEYCODE_NUMPAD_MULTIPLY
        269 -> KeyEvent.KEYCODE_NUMPAD_SUBTRACT
        270 -> KeyEvent.KEYCODE_NUMPAD_ADD
        271 -> KeyEvent.KEYCODE_NUMPAD_ENTER
        272 -> KeyEvent.KEYCODE_NUMPAD_EQUALS
        in 282..293 -> KeyEvent.KEYCODE_F1 + (sym - 282)
        303 -> KeyEvent.KEYCODE_SHIFT_RIGHT
        304 -> KeyEvent.KEYCODE_SHIFT_LEFT
        305 -> KeyEvent.KEYCODE_CTRL_RIGHT
        306 -> KeyEvent.KEYCODE_CTRL_LEFT
        307 -> KeyEvent.KEYCODE_ALT_RIGHT
        308 -> KeyEvent.KEYCODE_ALT_LEFT
        else -> -1
    }

    /** Reads [dataDir]/data/mugen.cfg if it changed since the last call. Cheap enough to call on every touch-down. */
    fun refresh(dataDir: File?, force: Boolean = false) {
        val f = if (dataDir != null) File(dataDir, "data/mugen.cfg") else cfgFile
        if (f == null) return
        cfgFile = f
        val stamp = if (f.exists()) f.lastModified() * 31 + f.length() else 0L
        if (!force && stamp == cfgStamp) return
        cfgStamp = stamp
        keys = try {
            if (stamp == 0L) {
                description = "data/mugen.cfg not found: defaults for P1, none for P2"
                arrayOf(defaultP1(), IntArray(Act.COUNT) { -1 })
            } else parse(f.readText(Charsets.ISO_8859_1))
        } catch (e: Exception) {
            Log.w(TAG, "mugen.cfg unreadable: $e")
            description = "data/mugen.cfg unreadable: $e"
            arrayOf(defaultP1(), IntArray(Act.COUNT) { -1 })
        }
    }

    private fun parse(text: String): Array<IntArray> {
        val groups = HashMap<String, HashMap<String, Int>>()
        var cur: HashMap<String, Int>? = null
        for (raw in text.lineSequence()) {
            val line = raw.substringBefore(';').trim()
            if (line.isEmpty()) continue
            if (line.startsWith("[")) {
                cur = groups.getOrPut(line.trim('[', ']', ' ').lowercase()) { HashMap() }
                continue
            }
            val eq = line.indexOf('=')
            if (eq <= 0 || cur == null) continue
            val v = line.substring(eq + 1).trim().toIntOrNull() ?: continue
            cur[line.substring(0, eq).trim().lowercase()] = v
        }
        val names = arrayOf("crouch", "", "left", "right", "a", "b", "c", "x", "y", "z", "start", "")
        val out = arrayOf(IntArray(Act.COUNT) { -1 }, IntArray(Act.COUNT) { -1 })
        val desc = StringBuilder()
        for (p in 0..1) {
            val g = groups["p${p + 1} keys"]
            if (g == null) {
                if (p == 0) System.arraycopy(defaultP1(), 0, out[0], 0, Act.COUNT)
                desc.append("P${p + 1}: ").append(if (p == 0) "no [P1 Keys] group: defaults" else "no [P2 Keys] group: unassigned").append('\n')
                continue
            }
            for (i in 0 until Act.COUNT) {
                val sym = when (i) {
                    Act.UP -> g["jump"]
                    Act.DOWN -> g["crouch"]
                    Act.ESC -> 27
                    else -> g[names[i]]
                }
                out[p][i] = if (sym == null || sym == 0 || sym == 0x200) -1 else sdlToAndroid(sym)
            }
            desc.append("P${p + 1}: ")
            for (i in 0 until Act.COUNT) {
                desc.append(Act.NAMES[i]).append('=').append(if (out[p][i] < 0) "-" else KeyEvent.keyCodeToString(out[p][i]).removePrefix("KEYCODE_")).append(' ')
            }
            desc.append('\n')
        }
        description = desc.toString().trimEnd()
        return out
    }
}
