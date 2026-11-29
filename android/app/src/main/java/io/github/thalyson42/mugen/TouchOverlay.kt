package io.github.thalyson42.mugen

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.Rect
import android.os.Build
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import org.libsdl.app.SDLActivity
import kotlin.math.hypot

/**
 * P10-min (D-024): minimal on-screen controls for player 1.
 *
 * A plain View drawn over the SDL SurfaceView (Canvas only, no OpenGL; it redraws only when a button changes). Touches
 * become Android key events handed to `SDLActivity.onNativeKeyDown/Up`, i.e. the same path as a hardware keyboard:
 * SDL2 -> sdl12-compat -> SDL_KEYDOWN/SDL_KEYUP -> the engine (`Events_Poll` / `Keyboard_HandleKey`). The engine is not
 * touched. Keys follow the default P1 mugen.cfg (SDL 1.2 codes): arrows 273..276, A ',' B '.' C '/', X 'l', Y ';',
 * Z ''', Start Enter, Esc 27.
 *
 * Only changes are sent (a held key is one keydown, no repeats). Every event rebuilds the wanted key set from all
 * fingers on the screen and sends the difference, so multitouch (walk + attack) and sliding between buttons work, and
 * [releaseAll] (pause, focus loss, cancel, resize, detach) cannot leave a key stuck.
 */
class TouchOverlay(context: Context) : View(context) {
    private companion object {
        const val TAG = "mugen-touch"

        // indices into KEYS / held / want
        const val K_UP = 0
        const val K_DOWN = 1
        const val K_LEFT = 2
        const val K_RIGHT = 3
        const val K_A = 4
        const val K_B = 5
        const val K_C = 6
        const val K_X = 7
        const val K_Y = 8
        const val K_Z = 9
        const val K_START = 10
        const val K_ESC = 11
        const val K_COUNT = 12

        val KEYS = intArrayOf(
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT,
            KeyEvent.KEYCODE_COMMA, KeyEvent.KEYCODE_PERIOD, KeyEvent.KEYCODE_SLASH,
            KeyEvent.KEYCODE_L, KeyEvent.KEYCODE_SEMICOLON, KeyEvent.KEYCODE_APOSTROPHE,
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_ESCAPE
        )
        val LABELS = arrayOf("A", "B", "C", "X", "Y", "Z")   // for K_A..K_Z

        const val OWN_NONE = 0
        const val OWN_DPAD = 1
        const val OWN_BUTTON = 2
        const val OWN_INERT = 3
        const val MAX_POINTERS = 32

        const val PREFS = "mugen-touch"
        const val PREF_VISIBLE = "visible"
    }

    private val held = BooleanArray(K_COUNT)       // what SDL has been told
    private val want = BooleanArray(K_COUNT)       // what the fingers say now
    private val owner = IntArray(MAX_POINTERS)     // per pointer id

    private var shown = true

    // layout (pixels), computed in onSizeChanged
    private var dpadX = 0f
    private var dpadY = 0f
    private var dpadR = 0f
    private var dpadDead = 0f
    private var btnR = 0f
    private val btnX = FloatArray(6)
    private val btnY = FloatArray(6)
    private val startRect = RectF()
    private val escRect = RectF()
    private var toggleX = 0f
    private var toggleY = 0f
    private var toggleR = 0f
    private var unit = 0f
    private val arrows = Array(4) { Path() }

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL; color = 0xFFFFFFFF.toInt() }
    private val ringPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; color = 0xFFFFFFFF.toInt(); alpha = 90 }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFFFFF.toInt(); alpha = 175; textAlign = Paint.Align.CENTER; isFakeBoldText = true
    }

    init {
        isFocusable = false
        isFocusableInTouchMode = false
        try {
            shown = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean(PREF_VISIBLE, true)
        } catch (e: Exception) {
            shown = true
        }
    }

    // ---- layout ----------------------------------------------------------------------------------------------

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        releaseAll()
        val u = minOf(w, h).toFloat()      // the short side (landscape: the height)
        unit = u
        val margin = 0.08f * u             // keeps clear of the system gesture edges

        dpadR = 0.23f * u
        dpadDead = 0.22f * dpadR
        dpadX = margin + dpadR
        dpadY = h - margin - dpadR

        btnR = 0.085f * u
        val step = 0.215f * u
        val rightCol = w - margin - btnR
        val bottomRow = h - margin - btnR
        // button index i = 0..5 is A B C X Y Z (the key index is K_A + i): bottom row A B C, top row X Y Z, left to right
        for (c in 0 until 3) {
            btnX[c] = rightCol - (2 - c) * step
            btnY[c] = bottomRow
            btnX[3 + c] = rightCol - (2 - c) * step
            btnY[3 + c] = bottomRow - step
        }

        val pw = 0.22f * u
        val ph = 0.095f * u
        val top = 0.05f * u
        escRect.set(margin, top, margin + pw, top + ph)
        startRect.set(w - margin - pw, top, w - margin, top + ph)
        toggleR = 0.045f * u
        toggleX = escRect.right + 0.06f * u + toggleR
        toggleY = top + ph / 2f

        ringPaint.strokeWidth = maxOf(1f, 0.008f * u)
        textPaint.textSize = 0.07f * u

        // direction arrows (small triangles) inside the pad
        val a = 0.62f * dpadR   // distance of the tip from the centre
        val b = 0.34f * dpadR   // distance of the base from the centre
        val s = 0.17f * dpadR   // half base width
        arrows[K_UP].apply { reset(); moveTo(dpadX, dpadY - a); lineTo(dpadX - s, dpadY - b); lineTo(dpadX + s, dpadY - b); close() }
        arrows[K_DOWN].apply { reset(); moveTo(dpadX, dpadY + a); lineTo(dpadX - s, dpadY + b); lineTo(dpadX + s, dpadY + b); close() }
        arrows[K_LEFT].apply { reset(); moveTo(dpadX - a, dpadY); lineTo(dpadX - b, dpadY - s); lineTo(dpadX - b, dpadY + s); close() }
        arrows[K_RIGHT].apply { reset(); moveTo(dpadX + a, dpadY); lineTo(dpadX + b, dpadY - s); lineTo(dpadX + b, dpadY + s); close() }
    }

    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        super.onLayout(changed, l, t, r, b)
        if (Build.VERSION.SDK_INT >= 29 && unit > 0f) {
            // ask the system not to treat swipes over the controls as the back gesture (it limits the height it honours)
            val w = r - l
            val h = b - t
            setSystemGestureExclusionRects(
                listOf(
                    Rect(0, 0, (dpadX + dpadR * 1.4f).toInt(), h),
                    Rect((w - 0.75f * unit).toInt(), 0, w, h)
                )
            )
        }
    }

    // ---- drawing (Canvas only; invalidated just when something changes) ---------------------------------------

    override fun onDraw(canvas: Canvas) {
        drawToggle(canvas)
        if (!shown) return

        // D-pad
        fillPaint.alpha = 34
        canvas.drawCircle(dpadX, dpadY, dpadR, fillPaint)
        canvas.drawCircle(dpadX, dpadY, dpadR, ringPaint)
        for (d in 0 until 4) {
            fillPaint.alpha = if (held[d]) 170 else 70
            canvas.drawPath(arrows[d], fillPaint)
        }

        // A B C X Y Z
        val fm = textPaint.fontMetrics
        val textDy = -(fm.ascent + fm.descent) / 2f
        for (i in 0 until 6) {
            fillPaint.alpha = if (held[K_A + i]) 130 else 34
            canvas.drawCircle(btnX[i], btnY[i], btnR, fillPaint)
            canvas.drawCircle(btnX[i], btnY[i], btnR, ringPaint)
            canvas.drawText(LABELS[i], btnX[i], btnY[i] + textDy, textPaint)
        }

        // Start, Esc
        val rad = escRect.height() / 2f
        val oldSize = textPaint.textSize
        textPaint.textSize = 0.045f * unit
        val fm2 = textPaint.fontMetrics
        val textDy2 = -(fm2.ascent + fm2.descent) / 2f
        fillPaint.alpha = if (held[K_ESC]) 130 else 34
        canvas.drawRoundRect(escRect, rad, rad, fillPaint)
        canvas.drawRoundRect(escRect, rad, rad, ringPaint)
        canvas.drawText("ESC", escRect.centerX(), escRect.centerY() + textDy2, textPaint)
        fillPaint.alpha = if (held[K_START]) 130 else 34
        canvas.drawRoundRect(startRect, rad, rad, fillPaint)
        canvas.drawRoundRect(startRect, rad, rad, ringPaint)
        canvas.drawText("START", startRect.centerX(), startRect.centerY() + textDy2, textPaint)
        textPaint.textSize = oldSize
    }

    private fun drawToggle(canvas: Canvas) {
        // the show/hide button: a small ring with a dot; very faint while the controls are hidden
        val a = if (shown) 90 else 55
        ringPaint.alpha = a
        canvas.drawCircle(toggleX, toggleY, toggleR, ringPaint)
        fillPaint.alpha = if (shown) 110 else 55
        canvas.drawCircle(toggleX, toggleY, toggleR * 0.35f, fillPaint)
        ringPaint.alpha = 90
    }

    // ---- touch -> keys ----------------------------------------------------------------------------------------

    private fun hitToggle(x: Float, y: Float): Boolean =
        hypot(x - toggleX, y - toggleY) <= toggleR * 1.8f

    /** Which key (K_A..K_Z, K_START, K_ESC) is under the point, or -1. */
    private fun hitButton(x: Float, y: Float): Int {
        var best = -1
        var bestD = btnR * 1.25f
        for (i in 0 until 6) {
            val d = hypot(x - btnX[i], y - btnY[i])
            if (d <= bestD) {
                bestD = d
                best = K_A + i
            }
        }
        if (best >= 0) return best
        val pad = 0.02f * unit
        if (x >= startRect.left - pad && x <= startRect.right + pad && y >= startRect.top - pad && y <= startRect.bottom + pad) return K_START
        if (x >= escRect.left - pad && x <= escRect.right + pad && y >= escRect.top - pad && y <= escRect.bottom + pad) return K_ESC
        return -1
    }

    private fun dpadOwned(): Boolean {
        for (o in owner) if (o == OWN_DPAD) return true
        return false
    }

    private fun claim(id: Int, x: Float, y: Float) {
        if (id < 0 || id >= MAX_POINTERS) return
        if (hitToggle(x, y)) {
            setShown(!shown)
            owner[id] = OWN_INERT
            return
        }
        if (!shown) {
            owner[id] = OWN_INERT
            return
        }
        owner[id] = when {
            !dpadOwned() && hypot(x - dpadX, y - dpadY) <= dpadR * 1.45f -> OWN_DPAD
            hitButton(x, y) >= 0 -> OWN_BUTTON
            else -> OWN_INERT
        }
    }

    private fun setShown(v: Boolean) {
        shown = v
        releaseAll()
        try {
            context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean(PREF_VISIBLE, v).apply()
        } catch (e: Exception) {
        }
        Log.i(TAG, "controls " + (if (v) "shown" else "hidden"))
        invalidate()
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        val action = e.actionMasked
        var skip = -1
        when (action) {
            MotionEvent.ACTION_DOWN -> {
                java.util.Arrays.fill(owner, OWN_NONE)
                requestUnbufferedDispatch(e)     // deliver touches without waiting for the next frame (lower latency)
                claim(e.getPointerId(0), e.getX(0), e.getY(0))
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                val i = e.actionIndex
                claim(e.getPointerId(i), e.getX(i), e.getY(i))
            }
            MotionEvent.ACTION_POINTER_UP -> {
                val i = e.actionIndex
                val id = e.getPointerId(i)
                if (id in 0 until MAX_POINTERS) owner[id] = OWN_NONE
                skip = i
            }
            MotionEvent.ACTION_UP -> {
                java.util.Arrays.fill(owner, OWN_NONE)
                skip = e.actionIndex
            }
            MotionEvent.ACTION_CANCEL -> {
                releaseAll()
                return true
            }
        }
        rebuild(e, skip)
        return true
    }

    /** Recomputes the wanted keys from every finger still down (except `skip`, the one that just went up). */
    private fun rebuild(e: MotionEvent, skip: Int) {
        java.util.Arrays.fill(want, false)
        if (shown) {
            for (i in 0 until e.pointerCount) {
                if (i == skip) continue
                val id = e.getPointerId(i)
                if (id < 0 || id >= MAX_POINTERS) continue
                val x = e.getX(i)
                val y = e.getY(i)
                when (owner[id]) {
                    OWN_DPAD -> applyDpad(x, y)
                    OWN_BUTTON -> {
                        val k = hitButton(x, y)
                        if (k >= 0) want[k] = true
                    }
                }
            }
        }
        apply()
    }

    private fun applyDpad(x: Float, y: Float) {
        val dx = x - dpadX
        val dy = y - dpadY
        val d = hypot(dx, dy)
        if (d < dpadDead) return
        val nx = dx / d
        val ny = dy / d
        val t = 0.38f      // sin(22.5 deg): eight sectors, the diagonals are 45 degrees wide
        if (nx > t) want[K_RIGHT] = true
        if (nx < -t) want[K_LEFT] = true
        if (ny > t) want[K_DOWN] = true
        if (ny < -t) want[K_UP] = true
    }

    /** Sends to SDL the difference between `want` and `held` (releases first, so left->right never has both down). */
    private fun apply() {
        var changed = false
        for (i in 0 until K_COUNT) {
            if (held[i] && !want[i]) {
                held[i] = false
                changed = true
                send(KEYS[i], false)
            }
        }
        for (i in 0 until K_COUNT) {
            if (!held[i] && want[i]) {
                held[i] = true
                changed = true
                send(KEYS[i], true)
            }
        }
        if (changed) invalidate()
    }

    private fun send(code: Int, down: Boolean) {
        try {
            if (down) SDLActivity.onNativeKeyDown(code) else SDLActivity.onNativeKeyUp(code)
        } catch (t: Throwable) {
            Log.w(TAG, "native key $code failed: $t")
        }
    }

    /** Lets go of everything: pause, focus loss, cancel, resize, controls hidden, view detached. */
    fun releaseAll() {
        java.util.Arrays.fill(owner, OWN_NONE)
        java.util.Arrays.fill(want, false)
        apply()
    }

    override fun onDetachedFromWindow() {
        releaseAll()
        super.onDetachedFromWindow()
    }

    override fun onVisibilityChanged(changedView: View, visibility: Int) {
        super.onVisibilityChanged(changedView, visibility)
        if (visibility != VISIBLE) releaseAll()
    }
}
