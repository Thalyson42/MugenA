package io.github.thalyson42.mugen

import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.util.TypedValue
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.FrameLayout
import android.widget.GridLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import kotlin.math.max
import kotlin.math.min

/**
 * P17 (D-096): the pause menu. A view drawn over the SDL surface (not a dialog: a dialog would take the window focus away
 * and the engine would treat that as losing the focus). Opening it pauses the fight (the Pause key), "Resume" closes it
 * and continues. It has: continue, one frame forward, leave the fight (the P1 Esc key), the switch that turns the engine's
 * debug keys on, and every debug shortcut of [DebugShortcuts] grouped, each one a button that sends the key combination
 * the original expects. The shortcuts stay greyed out (with a hint) until the debug keys are on. A gamepad moves with the
 * d-pad (focus), A / Enter presses, B / Back continues ([onPadKey]).
 */
class PauseMenuView(context: Context) : FrameLayout(context) {
    private val handler = Handler(Looper.getMainLooper())
    private val status: TextView
    private val debugBox: CheckBox
    private val body: LinearLayout
    private val items = ArrayList<Pair<Button, DebugShortcuts.Item>>()
    private var openedByMe = false          // this menu sent the Pause key that paused the fight

    val isOpen: Boolean get() = visibility == VISIBLE

    private val poll = object : Runnable {
        override fun run() {
            refresh()
            if (isOpen) handler.postDelayed(this, 300)
        }
    }

    private fun dp(v: Float): Int = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, resources.displayMetrics).toInt()

    private fun roundBg(color: Int, stroke: Int = 0): GradientDrawable = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(10f).toFloat()
        if (stroke != 0) setStroke(dp(2f), stroke)
    }

    private fun mkButton(text: String, onClick: () -> Unit): Button = Button(context).apply {
        this.text = text
        isAllCaps = false
        setTextColor(Color.WHITE)
        textSize = 13f
        minHeight = dp(44f)
        minimumHeight = dp(44f)
        background = roundBg(0xFF2B3A55.toInt())
        isFocusable = true
        isFocusableInTouchMode = false
        setOnFocusChangeListener { v, has -> v.background = roundBg(if (has) 0xFF3D7BFF.toInt() else 0xFF2B3A55.toInt(), if (has) Color.WHITE else 0) }
        setOnClickListener { onClick() }
    }

    init {
        visibility = GONE
        isClickable = true                      // swallows every touch: nothing reaches the game under the menu
        isFocusable = false
        setBackgroundColor(0xB0000000.toInt())

        val card = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            background = roundBg(0xFF141B2A.toInt())
            setPadding(dp(14f), dp(10f), dp(14f), dp(10f))
        }
        addView(card, LayoutParams(0, 0, Gravity.CENTER))     // sized in onMeasure of the parent (below)

        val title = TextView(context).apply {
            text = "Pause"
            setTextColor(Color.WHITE)
            textSize = 20f
            setTypeface(null, android.graphics.Typeface.BOLD)
        }
        status = TextView(context).apply { setTextColor(0xFFB0BEC5.toInt()); textSize = 12f }
        val head = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(title, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        head.addView(status)
        card.addView(head)

        val main = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        fun add(b: Button) = main.addView(b, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { setMargins(dp(3f), dp(6f), dp(3f), dp(2f)) })
        add(mkButton("Resume") { close() })
        add(mkButton("Frame step") { frameStep() })
        add(mkButton("Leave fight (Esc)") { leaveFight() })
        card.addView(main)

        debugBox = CheckBox(context).apply {
            text = "Allow debug keys"
            setTextColor(Color.WHITE)
            textSize = 13f
            isChecked = InputPrefs.debugForce
            setOnCheckedChangeListener { _, v ->
                InputPrefs.debugForce = v
                InputPrefs.save()
                Native.setDebugForce(v)
                refresh()
            }
        }
        card.addView(debugBox)

        body = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        card.addView(ScrollView(context).apply { addView(body) }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))
        buildItems()
    }

    private fun buildItems() {
        for (g in DebugShortcuts.GROUPS.indices) {
            body.addView(TextView(context).apply {
                text = DebugShortcuts.GROUPS[g]
                setTextColor(0xFF7FB0FF.toInt())
                textSize = 13f
                setTypeface(null, android.graphics.Typeface.BOLD)
                setPadding(dp(4f), dp(8f), 0, dp(2f))
            })
            val grid = GridLayout(context).apply { columnCount = 2 }
            for (item in DebugShortcuts.ITEMS) {
                if (item.group != g) continue
                val b = mkButton(item.label + "\n" + item.shortcut) { press(item) }
                b.textSize = 12f
                items.add(Pair(b, item))
                grid.addView(b, GridLayout.LayoutParams(GridLayout.spec(GridLayout.UNDEFINED, 1f), GridLayout.spec(GridLayout.UNDEFINED, 1f)).apply {
                    width = 0
                    setMargins(dp(3f), dp(3f), dp(3f), dp(3f))
                })
            }
            body.addView(grid)
        }
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val w = MeasureSpec.getSize(widthMeasureSpec)
        val h = MeasureSpec.getSize(heightMeasureSpec)
        val card = getChildAt(0)
        (card.layoutParams as LayoutParams).apply {
            width = min(dp(640f), (w * 0.92f).toInt())
            height = max(dp(200f), (h * 0.94f).toInt())
        }
        super.onMeasure(widthMeasureSpec, heightMeasureSpec)
    }

    /** Shows the menu and pauses the fight (the Pause key) unless it is already paused. */
    fun open() {
        if (isOpen) return
        lastDirection = 0
        debugBox.isChecked = InputPrefs.debugForce
        GamepadInput.releaseAll()
        val f = PauseControl.flags()
        openedByMe = (f and PauseControl.F_PAUSED) == 0
        if (openedByMe) DebugShortcuts.tapPause()
        visibility = VISIBLE
        refresh()
        handler.removeCallbacks(poll)
        handler.postDelayed(poll, 300)
        post { findFirstButton(getChildAt(0))?.requestFocus() }
        Log.i("mugen-input", "pause menu open (paused by the menu: $openedByMe)")
    }

    private fun findFirstButton(v: View): Button? {
        if (v is Button) return v
        if (v is android.view.ViewGroup) for (i in 0 until v.childCount) findFirstButton(v.getChildAt(i))?.let { return it }
        return null
    }

    /** Hides the menu and continues the fight (the Pause key again, if the fight is still paused). */
    fun close() {
        if (!isOpen) return
        visibility = GONE
        handler.removeCallbacks(poll)
        if (PauseControl.paused()) DebugShortcuts.tapPause()
        Log.i("mugen-input", "pause menu closed")
    }

    private fun frameStep() {
        if (!PauseControl.paused()) {
            toast("Game is not paused")
            return
        }
        DebugShortcuts.fire(DebugShortcuts.byId(19)!!)
    }

    private fun leaveFight() {
        val k = KeyMap.keys[0][Act.ESC]
        if (k < 0) {
            toast("No Esc key assigned for P1")
            return
        }
        visibility = GONE
        handler.removeCallbacks(poll)
        // Esc itself cancels the pause in the engine (Game_ReadInput), so no Pause key here
        KeyInjector.press(k)
        handler.postDelayed({ KeyInjector.release(k) }, 120)
    }

    private fun press(item: DebugShortcuts.Item) {
        val f = PauseControl.flags()
        if (item.needsDebug && (f and PauseControl.F_DEBUG) == 0) {
            toast("Enable debug keys first")
            return
        }
        DebugShortcuts.fire(item)
    }

    private fun toast(t: String) = Toast.makeText(context, t, Toast.LENGTH_SHORT).show()

    /** The status text and the greyed-out shortcuts follow the engine. */
    private fun refresh() {
        val f = PauseControl.flags()
        val fight = (f and PauseControl.F_FIGHT) != 0
        val paused = (f and PauseControl.F_PAUSED) != 0
        val dbg = (f and PauseControl.F_DEBUG) != 0
        status.text = when {
            !fight -> "No active fight"
            paused -> "Paused"
            else -> "Playing"
        }
        for ((b, item) in items) b.alpha = if (item.needsDebug && !dbg) 0.45f else 1f
    }

    private var lastDirection = 0

    /** The pause menu owns analog navigation too. Never send trigger commands through it. */
    fun onPadMotion(event: MotionEvent) {
        val x = event.getAxisValue(MotionEvent.AXIS_HAT_X) + event.getAxisValue(MotionEvent.AXIS_X)
        val y = event.getAxisValue(MotionEvent.AXIS_HAT_Y) + event.getAxisValue(MotionEvent.AXIS_Y)
        val code = when {
            y < -.55f -> KeyEvent.KEYCODE_DPAD_UP
            y > .55f -> KeyEvent.KEYCODE_DPAD_DOWN
            x < -.55f -> KeyEvent.KEYCODE_DPAD_LEFT
            x > .55f -> KeyEvent.KEYCODE_DPAD_RIGHT
            else -> 0
        }
        if (code != 0 && code != lastDirection) onPadKey(KeyEvent(KeyEvent.ACTION_DOWN,code))
        lastDirection = code
    }

    /** A gamepad button while the menu is open: the d-pad moves the focus, A / Enter presses, B / Back continues. True when used. */
    fun onPadKey(e: KeyEvent): Boolean {
        val down = e.action == KeyEvent.ACTION_DOWN
        when (e.keyCode) {
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT -> {
                if (down) {
                    val dir = when (e.keyCode) {
                        KeyEvent.KEYCODE_DPAD_UP -> FOCUS_UP
                        KeyEvent.KEYCODE_DPAD_DOWN -> FOCUS_DOWN
                        KeyEvent.KEYCODE_DPAD_LEFT -> FOCUS_LEFT
                        else -> FOCUS_RIGHT
                    }
                    val cur = findFocus()
                    val next = if (cur != null) cur.focusSearch(dir) else null
                    (next ?: findFirstButton(getChildAt(0)))?.requestFocus()
                    (findFocus())?.let { f -> f.requestRectangleOnScreen(android.graphics.Rect(0, 0, f.width, f.height)) }
                }
                return true
            }
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_DPAD_CENTER, KeyEvent.KEYCODE_ENTER -> {
                if (down && e.repeatCount == 0) findFocus()?.performClick()
                return true
            }
            KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BACK -> {
                if (down && e.repeatCount == 0) close()
                return true
            }
        }
        // the pause button itself closes it too
        if (down && e.repeatCount == 0 && PadBindings.action(e.keyCode) == Commands.PAUSE) {
            close()
            return true
        }
        return KeyEvent.isGamepadButton(e.keyCode)
    }
}
