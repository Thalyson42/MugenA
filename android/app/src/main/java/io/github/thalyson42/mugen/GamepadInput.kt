package io.github.thalyson42.mugen

import android.util.Log
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import kotlin.math.max

/**
 * P10 (D-040): gamepads (and any device with gamepad/joystick buttons) become keyboard keys of player 1 / player 2.
 *
 * Why not the engine's own joystick path: it opens the joysticks once at start (no hot-plug) and its [P1 Joystick] map
 * uses the raw button numbers of each pad. Here [MugenActivity] hands every gamepad event to this object BEFORE SDL sees
 * it (so the engine's joystick code gets nothing and cannot double the input) and the result goes out through
 * [KeyInjector] with the keys of [KeyMap]: whatever the player's [Pn Keys] say. The first gamepad that sends something
 * is player 1, the second player 2; a slot is freed when its device goes away. Keyboards are not touched: their keys
 * reach SDL as they are, and the engine's own key configuration screen applies to them.
 */
object GamepadInput {
    private const val TAG = "mugen-input"
    private const val SLOTS = 2
    private const val STICK_ON = 0.55f
    private const val STICK_OFF = 0.35f

    private val slotDevice = IntArray(SLOTS) { -1 }
    private val want = Array(SLOTS) { BooleanArray(Act.COUNT) }
    private val held = Array(SLOTS) { BooleanArray(Act.COUNT) }
    private val heldCode = Array(SLOTS) { IntArray(Act.COUNT) { -1 } }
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
                clear(i)
                slotDevice[i] = deviceId
                Log.i(TAG, "gamepad $deviceId is player ${i + 1}")
                return i
            }
        }
        return -1
    }

    // Keep menu navigation fixed. Also accept mapped C/Z for character pages.
    private fun command(code: Int, fight: Boolean): Int {
        if (fight) return PadBindings.action(code)
        return when (code) {
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_DPAD_CENTER -> Act.A
            KeyEvent.KEYCODE_BUTTON_B -> Act.B
            KeyEvent.KEYCODE_BUTTON_START -> Act.START
            KeyEvent.KEYCODE_BUTTON_SELECT -> Act.ESC
            KeyEvent.KEYCODE_BUTTON_C -> Act.C
            KeyEvent.KEYCODE_BUTTON_Z -> Act.Z
            else -> {
                val direction = directions.indexOf(code)
                if (direction >= 0) return direction
                val mapped = PadBindings.action(code)
                if (mapped == Act.C || mapped == Act.Z) mapped else -1
            }
        }
    }

    /** True when the event belonged to a gamepad and was consumed (it must not reach SDL). */
    fun onKey(e: KeyEvent): Boolean {
        if (!isPadKey(e.keyCode) || !(isPad(e.source) || isPad(e.device?.sources ?: 0))) return false
        if (e.repeatCount > 0) return true
        val s = slotFor(e.deviceId)
        if (s < 0) return true
        val down = e.action == KeyEvent.ACTION_DOWN
        if (down) digital[s].add(e.keyCode) else digital[s].remove(e.keyCode)
        apply(s)
        return true
    }

    /** Left stick and hat of a joystick-class device. True when consumed. */
    fun onMotion(e: MotionEvent): Boolean {
        if ((e.source and InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK || e.action != MotionEvent.ACTION_MOVE) return false
        val s = slotFor(e.deviceId)
        if (s < 0) return true
        val x = e.getAxisValue(MotionEvent.AXIS_X)
        val y = e.getAxisValue(MotionEvent.AXIS_Y)
        axis(stick[s], Act.LEFT, Act.RIGHT, x)
        axis(stick[s], Act.UP, Act.DOWN, y)
        val hx = e.getAxisValue(MotionEvent.AXIS_HAT_X)
        val hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y)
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
            val id = command(code, PauseControl.inFight())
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
        val keys = KeyMap.keys[s]
        for (i in 0 until Act.COUNT) {
            if (held[s][i] && !want[s][i]) {
                held[s][i] = false
                KeyInjector.release(heldCode[s][i])
            }
        }
        for (i in 0 until Act.COUNT) {
            if (!held[s][i] && want[s][i] && keys[i] >= 0) {
                held[s][i] = true
                heldCode[s][i] = keys[i]
                KeyInjector.press(keys[i])
            }
        }
        specials?.forEach(Commands::trigger)
    }

    /** A device went away: its keys go up and its slot is free. */
    fun onDeviceRemoved(deviceId: Int) {
        val s = slotDevice.indexOf(deviceId)
        if (s < 0) return
        clear(s)
        slotDevice[s] = -1
        Log.i(TAG, "gamepad $deviceId (player ${s + 1}) removed")
    }

    private fun clear(s: Int) {
        java.util.Arrays.fill(want[s], false)
        digital[s].clear()
        axes[s].clear()
        java.util.Arrays.fill(stick[s], false)
        apply(s)
    }

    /** Pause, focus loss: nothing stays pressed. */
    fun releaseAll() {
        for (s in 0 until SLOTS) clear(s)
    }
}
