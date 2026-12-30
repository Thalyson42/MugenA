package io.github.thalyson42.mugen

import android.util.Log
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import kotlin.math.max

/** Assign gamepads in first-use order. Publish the logical buttons directly to
 * the engine, so keyboard configuration and SDL key translation cannot
 * change the selected command or merge players. Android UI thread only. */
object GamepadInput {
    private const val TAG = "mugen-input"
    private const val SLOTS = PadBindings.PLAYERS
    private const val STICK_ON = 0.55f
    private const val STICK_OFF = 0.35f

    private val slotDevice = IntArray(SLOTS) { -1 }
    private val want = Array(SLOTS) { BooleanArray(Act.COUNT) }
    private val digital = Array(SLOTS) { mutableSetOf<Int>() }
    private val axes = Array(SLOTS) { mutableSetOf<Int>() }
    private val active = Array(SLOTS) { mutableMapOf<Int, Int>() }
    private val directions = intArrayOf(KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN,
        KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT)
    private val stick = Array(SLOTS) { BooleanArray(4) }      // left stick, with hysteresis

    /** Human readable list of the connected pads and their player, for the settings screen. */
    fun describe(): String {
        val sb = StringBuilder()
        for (id in InputDevice.getDeviceIds()) {
            val d = InputDevice.getDevice(id) ?: continue
            if (!isPad(d.sources)) continue
            val s = slotDevice.indexOf(id)
            sb.append(d.name).append(if (s >= 0) "  ->  P${s + 1}" else "  (not used yet: press a button)").append('\n')
        }
        return if (sb.isEmpty()) "No gamepad connected" else sb.toString().trimEnd()
    }

    fun isPad(sources: Int): Boolean =
        (sources and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (sources and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK

    private fun isPadKey(code: Int): Boolean =
        KeyEvent.isGamepadButton(code) || code == KeyEvent.KEYCODE_DPAD_UP || code == KeyEvent.KEYCODE_DPAD_DOWN ||
            code == KeyEvent.KEYCODE_DPAD_LEFT || code == KeyEvent.KEYCODE_DPAD_RIGHT || code == KeyEvent.KEYCODE_DPAD_CENTER

    private fun slotFor(deviceId: Int): Int {
        val s = slotDevice.indexOf(deviceId)
        if (s >= 0) return s
        for (i in 0 until SLOTS) {
            if (slotDevice[i] < 0 || InputDevice.getDevice(slotDevice[i]) == null) {
                if (slotDevice[i] >= 0) onDeviceRemoved(slotDevice[i])
                slotDevice[i] = deviceId
                Native.padState(i, 0)
                Log.i(TAG, "gamepad $deviceId is player ${i + 1}")
                return i
            }
        }
        return -1
    }

    // Keep menu navigation fixed. Also accept mapped C/Z for character pages.
    private fun command(player: Int, code: Int, fight: Boolean): Int {
        val mapped = PadBindings.action(player, code)
        if (fight || (mapped == Commands.PAUSE && PauseControl.fightScreen())) return mapped
        return when (code) {
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_DPAD_CENTER -> Act.A
            KeyEvent.KEYCODE_BUTTON_B -> Act.B
            KeyEvent.KEYCODE_BUTTON_Y -> Act.Y
            KeyEvent.KEYCODE_BUTTON_START -> Act.START
            KeyEvent.KEYCODE_BUTTON_C -> Act.C
            KeyEvent.KEYCODE_BUTTON_Z -> Act.Z
            else -> {
                val direction = directions.indexOf(code)
                if (direction >= 0) return direction
                // Keep both page directions reachable even if a shoulder
                // was rebound to another command or both share one action.
                if (code == KeyEvent.KEYCODE_BUTTON_L1 || code == KeyEvent.KEYCODE_BUTTON_R1) {
                    val left = PadBindings.action(player, KeyEvent.KEYCODE_BUTTON_L1)
                    val right = PadBindings.action(player, KeyEvent.KEYCODE_BUTTON_R1)
                    val reversed = left == Act.Z || (left != Act.C && right == Act.C)
                    return if ((code == KeyEvent.KEYCODE_BUTTON_L1) != reversed) Act.C else Act.Z
                }
                if (mapped == Act.C || mapped == Act.Z) mapped else Commands.OFF
            }
        }
    }

    /** True when the event belonged to a gamepad and was consumed (it must not reach SDL). */
    fun onKey(e: KeyEvent): Boolean {
        if (!isPadKey(e.keyCode) || !(isPad(e.source) || isPad(e.device?.sources ?: 0))) return false
        if (e.repeatCount > 0) return true
        val down = e.action == KeyEvent.ACTION_DOWN
        val s = if (down) slotFor(e.deviceId) else slotDevice.indexOf(e.deviceId)
        if (s < 0) return true
        if (down) digital[s].add(e.keyCode) else digital[s].remove(e.keyCode)
        apply(s)
        return true
    }

    /** Left stick and hat of a joystick-class device. True when consumed. */
    fun onMotion(e: MotionEvent): Boolean {
        if ((e.source and InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK || e.action != MotionEvent.ACTION_MOVE) return false
        val x = e.getAxisValue(MotionEvent.AXIS_X)
        val y = e.getAxisValue(MotionEvent.AXIS_Y)
        val hx = e.getAxisValue(MotionEvent.AXIS_HAT_X)
        val hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y)
        // Drift and neutral reports must not claim a slot ahead of a real press.
        if (e.deviceId !in slotDevice && kotlin.math.abs(x) <= STICK_ON && kotlin.math.abs(y) <= STICK_ON &&
            kotlin.math.abs(hx) <= .5f && kotlin.math.abs(hy) <= .5f &&
            max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE)) <= STICK_ON &&
            max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS)) <= STICK_ON) return true
        val s = slotFor(e.deviceId)
        if (s < 0) return true
        axis(stick[s], Act.LEFT, Act.RIGHT, x)
        axis(stick[s], Act.UP, Act.DOWN, y)
        val a = axes[s]
        fun set(code: Int, pressed: Boolean) {
            if (pressed) a.add(code) else a.remove(code)
        }
        set(directions[Act.LEFT], hx < -.5f)
        set(directions[Act.RIGHT], hx > .5f)
        set(directions[Act.UP], hy < -.5f)
        set(directions[Act.DOWN], hy > .5f)
        fun trigger(code: Int, axis: Int, alternate: Int) {
            val value = max(e.getAxisValue(axis), e.getAxisValue(alternate))
            set(code, value > if (code in a) STICK_OFF else STICK_ON)
        }
        trigger(KeyEvent.KEYCODE_BUTTON_L2, MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE)
        trigger(KeyEvent.KEYCODE_BUTTON_R2, MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS)
        apply(s)
        return true
    }

    /** Stick axis with hysteresis: [neg] when below -ON (until above -OFF), [pos] when above ON (until below OFF). */
    private fun axis(state: BooleanArray, neg: Int, pos: Int, v: Float) {
        state[neg] = if (state[neg]) v < -STICK_OFF else v < -STICK_ON
        state[pos] = if (state[pos]) v > STICK_OFF else v > STICK_ON
    }

    private fun apply(s: Int) {
        // Some pads send both a key and an axis for one trigger. Fire only on the combined edge.
        val down = active[s]
        var specials: MutableList<Int>? = null
        down.keys.retainAll { it in axes[s] || it in digital[s] }
        fun start(code: Int) {
            if (code in down) return
            val id = command(s, code, PauseControl.inFight())
            down[code] = id
            if (id >= Commands.PAUSE) {
                if (specials == null) specials = mutableListOf()
                specials?.add(id)
            }
        }
        digital[s].forEach(::start)
        axes[s].forEach(::start)
        want[s].fill(false)
        for (d in 0 until 4) want[s][d] = stick[s][d]
        for (id in down.values) if (id in 0 until Act.COUNT) want[s][id] = true
        // opposite directions never go down together (the engine would see both)
        if (want[s][Act.LEFT] && want[s][Act.RIGHT]) {
            want[s][Act.LEFT] = false
            want[s][Act.RIGHT] = false
        }
        if (want[s][Act.UP] && want[s][Act.DOWN]) {
            want[s][Act.UP] = false
            want[s][Act.DOWN] = false
        }
        var mask = 0
        for (i in 0 until Act.COUNT) if (want[s][i]) mask = mask or (1 shl i)
        Native.padState(s, mask)
        specials?.forEach(Commands::trigger)
    }

    /** A device went away: its keys go up and its slot is free. */
    fun onDeviceRemoved(deviceId: Int) {
        val s = slotDevice.indexOf(deviceId)
        if (s < 0) return
        clear(s)
        Native.padState(s, -1)
        slotDevice[s] = -1
        Log.i(TAG, "gamepad $deviceId (player ${s + 1}) removed")
    }

    private fun clear(s: Int) {
        java.util.Arrays.fill(want[s], false)
        digital[s].clear()
        axes[s].clear()
        java.util.Arrays.fill(stick[s], false)
        active[s].clear()
        if (slotDevice[s] >= 0) Native.padState(s, 0)
    }

    /** Pause, focus loss: nothing stays pressed. */
    fun releaseAll() {
        for (s in 0 until SLOTS) clear(s)
    }
}
