package io.github.thalyson42.mugen

import android.content.Context
import android.content.SharedPreferences
import android.view.KeyEvent

/**
 * P10 (D-040): the user's input settings (SharedPreferences "mugen-input"): look and layout of the touch controls and
 * the gamepad button map. Read by [TouchOverlay] and [GamepadInput], written by [ControlsActivity] and by the overlay's
 * edit mode.
 */
object InputPrefs {
    const val GROUPS = 4                    // layout groups the overlay can move: 0 d-pad, 1 A..Z, 2 Start, 3 Esc
    const val G_DPAD = 0
    const val G_FACE = 1
    const val G_START = 2
    const val G_ESC = 3

    /** P13b (D-074): extra buttons / macros of the touch overlay. Each one presses the actions of its mask together. */
    const val MAX_EXTRA = 9
    const val EXTRA_ACTS = 11               // Act.UP .. Act.START can be in an extra button (Esc stays out)
    private val SHORT = arrayOf("\u2191", "\u2193", "\u2190", "\u2192", "A", "B", "C", "X", "Y", "Z", "St")

    private const val NAME = "mugen-input"
    private var sp: SharedPreferences? = null

    var scale = 1.0f            // size of the controls, 0.6 .. 1.6
    var opacity = 1.0f          // 0.3 .. 2.5 (1.0 = the P10-min look)
    var overlayPlayer = 0       // which player the overlay controls (0 = P1, 1 = P2)
    /** Offsets of the layout groups from their default place, as a fraction of the screen width / height. */
    val offX = FloatArray(GROUPS)
    val offY = FloatArray(GROUPS)

    var extraCount = 0
    val exMask = IntArray(MAX_EXTRA)                    // bit i = Act.i (i < EXTRA_ACTS)
    val exLabel = Array(MAX_EXTRA) { "" }               // "" = automatic (the actions joined with +)
    val exScale = FloatArray(MAX_EXTRA) { 1f }          // size relative to the A..Z buttons, 0.6 .. 1.6
    val exOffX = FloatArray(MAX_EXTRA)                  // offset from the default place, fraction of the screen width / height
    val exOffY = FloatArray(MAX_EXTRA)

    /** The text on extra button [k]. */
    fun extraText(k: Int): String {
        if (exLabel[k].isNotEmpty()) return exLabel[k]
        if (exDbg[k] >= 0) return DebugShortcuts.byId(exDbg[k])?.short ?: "?"
        val sb = StringBuilder()
        for (a in 0 until EXTRA_ACTS) {
            if ((exMask[k] and (1 shl a)) != 0) {
                if (sb.isNotEmpty()) sb.append('+')
                sb.append(SHORT[a])
            }
        }
        return if (sb.isEmpty()) "?" else sb.toString()
    }

    /** Adds an extra button (action A), returns its index, or -1 when the list is full. */
    fun addExtra(): Int {
        if (extraCount >= MAX_EXTRA) return -1
        val k = extraCount++
        exMask[k] = 1 shl Act.A
        exDbg[k] = -1
        exLabel[k] = ""
        exScale[k] = 1f
        exOffX[k] = 0f
        exOffY[k] = 0f
        save()
        return k
    }

    fun removeExtra(k: Int) {
        if (k < 0 || k >= extraCount) return
        for (i in k until MAX_EXTRA - 1) {
            exMask[i] = exMask[i + 1]
            exDbg[i] = exDbg[i + 1]
            exLabel[i] = exLabel[i + 1]
            exScale[i] = exScale[i + 1]
            exOffX[i] = exOffX[i + 1]
            exOffY[i] = exOffY[i + 1]
        }
        exDbg[MAX_EXTRA - 1] = -1
        extraCount--
        save()
    }

    /** P17 (D-095, D-096): the pause button, the pause menu with the debug shortcuts, the debug switch, the pad's pause button. */
    var pauseButton = true      // the round "II" button of the touch controls (next to Esc)
    var pauseMenu = true        // pause opens the pause menu (off: pause / unpause directly)
    var debugForce = false      // the engine's debug keys on without editing mugen.cfg (Native.setDebugForce)
    var padPause = KeyEvent.KEYCODE_BUTTON_THUMBR       // gamepad button of the pause (menu); 0 = none
    /** Extra button k fires debug shortcut exDbg[k] (see [DebugShortcuts]) instead of pressing game actions; -1 = actions. */
    val exDbg = IntArray(MAX_EXTRA) { -1 }

    /** Gamepad button (Android key code) for Act.A .. Act.ESC; index = Act.*, entries below Act.A are unused. */
    val padMap = IntArray(Act.COUNT)

    fun defaultPadMap(): IntArray {
        val m = IntArray(Act.COUNT)
        m[Act.A] = KeyEvent.KEYCODE_BUTTON_X
        m[Act.B] = KeyEvent.KEYCODE_BUTTON_Y
        m[Act.C] = KeyEvent.KEYCODE_BUTTON_R1
        m[Act.X] = KeyEvent.KEYCODE_BUTTON_A
        m[Act.Y] = KeyEvent.KEYCODE_BUTTON_B
        m[Act.Z] = KeyEvent.KEYCODE_BUTTON_L1
        m[Act.START] = KeyEvent.KEYCODE_BUTTON_START
        m[Act.ESC] = KeyEvent.KEYCODE_BUTTON_SELECT
        return m
    }

    fun load(context: Context) {
        val p = context.applicationContext.getSharedPreferences(NAME, Context.MODE_PRIVATE)
        sp = p
        scale = p.getFloat("scale", 1.0f).coerceIn(0.6f, 1.6f)
        opacity = p.getFloat("opacity", 1.0f).coerceIn(0.3f, 2.5f)
        overlayPlayer = p.getInt("player", 0).coerceIn(0, 1)
        for (g in 0 until GROUPS) {
            offX[g] = p.getFloat("offx$g", 0f).coerceIn(-1f, 1f)
            offY[g] = p.getFloat("offy$g", 0f).coerceIn(-1f, 1f)
        }
        val d = defaultPadMap()
        for (i in Act.A until Act.COUNT) padMap[i] = p.getInt("pad$i", d[i])
        extraCount = p.getInt("exn", 0).coerceIn(0, MAX_EXTRA)
        pauseButton = p.getBoolean("pausebtn", true)
        pauseMenu = p.getBoolean("pausemenu", true)
        debugForce = p.getBoolean("dbgforce", false)
        padPause = p.getInt("padpause", KeyEvent.KEYCODE_BUTTON_THUMBR)
        for (k in 0 until MAX_EXTRA) {
            exDbg[k] = p.getInt("exd$k", -1).let { if (it >= 0 && DebugShortcuts.byId(it) == null) -1 else it }
            exMask[k] = p.getInt("exm$k", 1 shl Act.A) and ((1 shl EXTRA_ACTS) - 1)
            if (exMask[k] == 0 && exDbg[k] < 0) exMask[k] = 1 shl Act.A
            exLabel[k] = (p.getString("exl$k", "") ?: "").take(4)
            exScale[k] = p.getFloat("exs$k", 1f).coerceIn(0.6f, 1.6f)
            exOffX[k] = p.getFloat("exx$k", 0f).coerceIn(-1f, 1f)
            exOffY[k] = p.getFloat("exy$k", 0f).coerceIn(-1f, 1f)
        }
    }

    fun save() {
        val e = (sp ?: return).edit()
        e.putFloat("scale", scale).putFloat("opacity", opacity)
            .putInt("player", overlayPlayer)
        for (g in 0 until GROUPS) e.putFloat("offx$g", offX[g]).putFloat("offy$g", offY[g])
        for (i in Act.A until Act.COUNT) e.putInt("pad$i", padMap[i])
        e.putInt("exn", extraCount)
        e.putBoolean("pausebtn", pauseButton).putBoolean("pausemenu", pauseMenu).putBoolean("dbgforce", debugForce)
            .putInt("padpause", padPause)
        for (k in 0 until MAX_EXTRA) {
            e.putInt("exd$k", exDbg[k]).putInt("exm$k", exMask[k]).putString("exl$k", exLabel[k]).putFloat("exs$k", exScale[k])
                .putFloat("exx$k", exOffX[k]).putFloat("exy$k", exOffY[k])
        }
        e.apply()
    }

    fun resetLayout() {
        for (g in 0 until GROUPS) {
            offX[g] = 0f
            offY[g] = 0f
        }
        for (k in 0 until MAX_EXTRA) {      // the extra buttons stay, back at their default place
            exOffX[k] = 0f
            exOffY[k] = 0f
        }
        scale = 1.0f
        save()
    }

    fun resetPadMap() {
        padPause = KeyEvent.KEYCODE_BUTTON_THUMBR
        val d = defaultPadMap()
        for (i in Act.A until Act.COUNT) padMap[i] = d[i]
        save()
    }
}
