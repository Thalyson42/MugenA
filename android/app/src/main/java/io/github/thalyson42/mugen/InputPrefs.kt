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

    private const val NAME = "mugen-input"
    private var sp: SharedPreferences? = null

    var scale = 1.0f            // size of the controls, 0.6 .. 1.6
    var opacity = 1.0f          // 0.3 .. 2.5 (1.0 = the P10-min look)
    var haptics = true
    var floatingPad = false     // the d-pad appears where the left thumb lands
    var overlayPlayer = 0       // which player the overlay controls (0 = P1, 1 = P2)
    /** Offsets of the layout groups from their default place, as a fraction of the screen width / height. */
    val offX = FloatArray(GROUPS)
    val offY = FloatArray(GROUPS)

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
        haptics = p.getBoolean("haptics", true)
        floatingPad = p.getBoolean("floating", false)
        overlayPlayer = p.getInt("player", 0).coerceIn(0, 1)
        for (g in 0 until GROUPS) {
            offX[g] = p.getFloat("offx$g", 0f).coerceIn(-1f, 1f)
            offY[g] = p.getFloat("offy$g", 0f).coerceIn(-1f, 1f)
        }
        val d = defaultPadMap()
        for (i in Act.A until Act.COUNT) padMap[i] = p.getInt("pad$i", d[i])
    }

    fun save() {
        val e = (sp ?: return).edit()
        e.putFloat("scale", scale).putFloat("opacity", opacity).putBoolean("haptics", haptics)
            .putBoolean("floating", floatingPad).putInt("player", overlayPlayer)
        for (g in 0 until GROUPS) e.putFloat("offx$g", offX[g]).putFloat("offy$g", offY[g])
        for (i in Act.A until Act.COUNT) e.putInt("pad$i", padMap[i])
        e.apply()
    }

    fun resetLayout() {
        for (g in 0 until GROUPS) {
            offX[g] = 0f
            offY[g] = 0f
        }
        scale = 1.0f
        save()
    }

    fun resetPadMap() {
        val d = defaultPadMap()
        for (i in Act.A until Act.COUNT) padMap[i] = d[i]
        save()
    }
}
