package io.github.thalyson42.mugen

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.graphics.RectF
import android.os.Build
import android.util.Log
import android.view.MotionEvent
import android.view.View
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min

/**
 * P10-min (D-024) + P10 (D-040): on-screen controls for one player (P1 or P2, switchable).
 *
 * A plain View drawn over the SDL SurfaceView (Canvas only, no OpenGL; it redraws only when something changes). Touches
 * become Android key events handed to `SDLActivity.onNativeKeyDown/Up` through [KeyInjector], i.e. the same path as a
 * hardware keyboard: SDL2 -> sdl12-compat -> SDL_KEYDOWN/SDL_KEYUP -> the engine, which is not touched. The Android key
 * of each input comes from [KeyMap] (the player's [Pn Keys] of mugen.cfg).
 *
 * Only changes are sent (a held key is one keydown, no repeats). Every event rebuilds the wanted key set from all
 * fingers on the screen and sends the difference, so multitouch (walk + attack) and sliding between buttons work, and
 * [releaseAll] (pause, focus loss, cancel, resize, detach) cannot leave a key stuck.
 *
 * P10 additions: size / opacity from [InputPrefs]; P1/P2 button; always visible at start;
 * edit mode (long press on the round show/hide button): drag the d-pad, the A..Z block, Start and Esc, tap the round
 * button again to save.
 */
class TouchOverlay(context: Context) : View(context) {
    private companion object {
        const val TAG = "mugen-touch"
        val LABELS = arrayOf("A", "B", "C", "X", "Y", "Z")   // for Act.A .. Act.Z

        const val OWN_NONE = 0
        const val OWN_DPAD = 1
        const val OWN_BUTTON = 2
        const val OWN_INERT = 3
        const val OWN_TOGGLE = 4
        const val OWN_PLAYER = 5
        const val OWN_DRAG = 6        // edit mode: dragging layout group dragGroup[id]
        const val OWN_PAUSE = 7       // P17 (D-096): the pause button
        const val EXTRA_BASE = 100    // hitButton / hitGroup result for extra button k: EXTRA_BASE + k (P13b, D-074)
        const val MAX_POINTERS = 32
        const val LONG_PRESS_MS = 650L
    }

    private val held = BooleanArray(Act.COUNT)           // what SDL has been told
    private val heldCode = IntArray(Act.COUNT) { -1 }    // the Android key sent for it (the map may change while held)
    private val want = BooleanArray(Act.COUNT)           // what the fingers say now
    private val owner = IntArray(MAX_POINTERS)           // per pointer id
    private val dragGroup = IntArray(MAX_POINTERS)
    private val lastX = FloatArray(MAX_POINTERS)
    private val lastY = FloatArray(MAX_POINTERS)

    private var shown = true            // always visible at the start of a session (D-040); the button hides it for this session
    private var editing = false
    private var toggleLong = false      // the long press on the round button already fired

    // layout (pixels), computed by layout()
    private var homeDpadX = 0f
    private var homeDpadY = 0f
    private var dpadX = 0f
    private var dpadY = 0f
    private var dpadR = 0f
    private var dpadDead = 0f
    private var btnR = 0f
    private var faceX = 0f
    private var faceY = 0f
    private var faceStep = 0f
    private val btnX = FloatArray(6)
    private val btnY = FloatArray(6)
    private val startRect = RectF()
    private val escRect = RectF()
    private var toggleX = 0f
    private var toggleY = 0f
    private var toggleR = 0f
    private var playerX = 0f
    private var pauseX = 0f           // P17 (D-096): the pause button sits right of Esc and follows it
    private var pauseY = 0f
    private var pauseR = 0f
    private var unit = 0f
    private val arrows = Array(4) { Path() }

    // extra buttons / macros (P13b, D-074): centre and radius in pixels, whether a finger is on it
    private val exCx = FloatArray(InputPrefs.MAX_EXTRA)
    private val exCy = FloatArray(InputPrefs.MAX_EXTRA)
    private val exR = FloatArray(InputPrefs.MAX_EXTRA)
    private val exWant = BooleanArray(InputPrefs.MAX_EXTRA)
    private val exDown = BooleanArray(InputPrefs.MAX_EXTRA)

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL; color = 0xFFFFFFFF.toInt() }
    private val ringPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; color = 0xFFFFFFFF.toInt() }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFFFFF.toInt(); textAlign = Paint.Align.CENTER; isFakeBoldText = true
    }
    private val editPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE; color = 0xFFFFCC00.toInt(); strokeWidth = 4f
    }

    private val longPress = Runnable {
        toggleLong = true
        setEditing(!editing)
    }

    init {
        isFocusable = false
        isFocusableInTouchMode = false
        dragGroup.fill(-1)
    }

    /** The settings changed (opacity, size, layout, player): recompute and redraw. */
    fun reloadPrefs() {
        releaseAll()
        layout()
        invalidate()
    }

    private fun a(base: Int): Int = min(255, max(0, (base * InputPrefs.opacity).toInt()))

    // ---- layout ----------------------------------------------------------------------------------------------

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        releaseAll()
        layout()
    }

    private fun clampX(x: Float, r: Float) = x.coerceIn(r, max(r, width - r))
    private fun clampY(y: Float, r: Float) = y.coerceIn(r, max(r, height - r))

    private fun layout() {
        val w = width
        val h = height
        if (w <= 0 || h <= 0) return
        val s = InputPrefs.scale
        val u = min(w, h).toFloat()      // the short side (landscape: the height)
        unit = u
        val margin = 0.08f * u           // keeps clear of the system gesture edges
        val ox = InputPrefs.offX
        val oy = InputPrefs.offY

        dpadR = 0.23f * u * s
        dpadDead = 0.22f * dpadR
        homeDpadX = clampX(margin + dpadR + ox[InputPrefs.G_DPAD] * w, dpadR)
        homeDpadY = clampY(h - margin - dpadR + oy[InputPrefs.G_DPAD] * h, dpadR)
        if (!heldDpad()) {
            dpadX = homeDpadX
            dpadY = homeDpadY
        }

        btnR = 0.085f * u * s
        faceStep = 0.215f * u * s
        // centre of the A..Z block: three columns, two rows (bottom A B C, top X Y Z)
        val halfW = faceStep + btnR
        val halfH = faceStep / 2f + btnR
        faceX = clampX(w - margin - halfW + ox[InputPrefs.G_FACE] * w, halfW)
        faceY = clampY(h - margin - halfH + oy[InputPrefs.G_FACE] * h, halfH)
        for (c in 0 until 3) {
            btnX[c] = faceX + (c - 1) * faceStep
            btnY[c] = faceY + faceStep / 2f
            btnX[3 + c] = faceX + (c - 1) * faceStep
            btnY[3 + c] = faceY - faceStep / 2f
        }

        // extra buttons: rows of three above the X Y Z row, each moved by its own offset
        for (k in 0 until InputPrefs.extraCount) {
            val r = btnR * InputPrefs.exScale[k]
            val hx = faceX + ((k % 3) - 1) * faceStep
            val hy = faceY - faceStep * (1.5f + (k / 3))
            exR[k] = r
            exCx[k] = clampX(hx + InputPrefs.exOffX[k] * w, r)
            exCy[k] = clampY(hy + InputPrefs.exOffY[k] * h, r)
        }

        toggleR = 0.045f * u
        val top = 0.05f * u
        val pw = 0.22f * u * s
        val ph = 0.095f * u * s
        toggleX = margin + toggleR
        toggleY = top + 0.095f * u / 2f
        playerX = toggleX + 2.7f * toggleR
        val escLeft = playerX + toggleR * 1.6f + 0.03f * u
        var el = escLeft + ox[InputPrefs.G_ESC] * w
        var et = top + oy[InputPrefs.G_ESC] * h
        el = el.coerceIn(0f, max(0f, w - pw))
        et = et.coerceIn(0f, max(0f, h - ph))
        escRect.set(el, et, el + pw, et + ph)
        var sl = w - margin - pw + ox[InputPrefs.G_START] * w
        var st = top + oy[InputPrefs.G_START] * h
        sl = sl.coerceIn(0f, max(0f, w - pw))
        st = st.coerceIn(0f, max(0f, h - ph))
        startRect.set(sl, st, sl + pw, st + ph)
        pauseR = toggleR * 1.15f
        pauseX = clampX(escRect.right + 0.03f * u + pauseR, pauseR)
        pauseY = clampY(escRect.centerY(), pauseR)

        ringPaint.strokeWidth = max(1f, 0.008f * u)
        textPaint.textSize = 0.07f * u * s
        editPaint.strokeWidth = max(2f, 0.01f * u)
        buildArrows()
    }

    private fun buildArrows() {
        // direction arrows (small triangles) inside the pad
        val a = 0.62f * dpadR   // distance of the tip from the centre
        val b = 0.34f * dpadR   // distance of the base from the centre
        val s = 0.17f * dpadR   // half base width
        arrows[Act.UP].apply { reset(); moveTo(dpadX, dpadY - a); lineTo(dpadX - s, dpadY - b); lineTo(dpadX + s, dpadY - b); close() }
        arrows[Act.DOWN].apply { reset(); moveTo(dpadX, dpadY + a); lineTo(dpadX - s, dpadY + b); lineTo(dpadX + s, dpadY + b); close() }
        arrows[Act.LEFT].apply { reset(); moveTo(dpadX - a, dpadY); lineTo(dpadX - b, dpadY - s); lineTo(dpadX - b, dpadY + s); close() }
        arrows[Act.RIGHT].apply { reset(); moveTo(dpadX + a, dpadY); lineTo(dpadX + b, dpadY - s); lineTo(dpadX + b, dpadY + s); close() }
    }

    private fun heldDpad(): Boolean {
        for (o in owner) if (o == OWN_DPAD) return true
        return false
    }

    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        super.onLayout(changed, l, t, r, b)
        if (Build.VERSION.SDK_INT >= 29 && unit > 0f) {
            // ask the system not to treat swipes over the controls as the back gesture (it limits the height it honours)
            val w = r - l
            val h = b - t
            setSystemGestureExclusionRects(
                listOf(
                    Rect(0, 0, (homeDpadX + dpadR * 1.4f).toInt(), h),
                    Rect((faceX - faceStep - btnR * 1.5f).toInt().coerceAtLeast(0), 0, w, h)
                )
            )
        }
    }

    // ---- drawing (Canvas only; invalidated just when something changes) ---------------------------------------

    override fun onDraw(canvas: Canvas) {
        drawToggle(canvas)
        if (!shown) return
        ringPaint.alpha = a(90)

        // D-pad
        fillPaint.alpha = a(34)
        canvas.drawCircle(dpadX, dpadY, dpadR, fillPaint)
        canvas.drawCircle(dpadX, dpadY, dpadR, ringPaint)
        for (d in 0 until 4) {
            fillPaint.alpha = a(if (held[d]) 170 else 70)
            canvas.drawPath(arrows[d], fillPaint)
        }

        // A B C X Y Z
        textPaint.alpha = a(175)
        textPaint.textSize = 0.07f * unit * InputPrefs.scale
        val fm = textPaint.fontMetrics
        val textDy = -(fm.ascent + fm.descent) / 2f
        for (i in 0 until 6) {
            fillPaint.alpha = a(if (held[Act.A + i]) 130 else 34)
            canvas.drawCircle(btnX[i], btnY[i], btnR, fillPaint)
            canvas.drawCircle(btnX[i], btnY[i], btnR, ringPaint)
            canvas.drawText(LABELS[i], btnX[i], btnY[i] + textDy, textPaint)
        }

        // extra buttons and macros
        for (k in 0 until InputPrefs.extraCount) {
            fillPaint.alpha = a(if (exDown[k]) 130 else 34)
            canvas.drawCircle(exCx[k], exCy[k], exR[k], fillPaint)
            canvas.drawCircle(exCx[k], exCy[k], exR[k], ringPaint)
            val t = InputPrefs.extraText(k)
            val base = 0.07f * unit * InputPrefs.scale
            textPaint.textSize = base
            val tw = textPaint.measureText(t)
            val maxW = exR[k] * 1.7f
            if (tw > maxW) textPaint.textSize = base * maxW / tw
            val fmx = textPaint.fontMetrics
            canvas.drawText(t, exCx[k], exCy[k] - (fmx.ascent + fmx.descent) / 2f, textPaint)
        }

        // pause button (two bars)
        if (InputPrefs.pauseButton) {
            ringPaint.alpha = a(90)
            canvas.drawCircle(pauseX, pauseY, pauseR, ringPaint)
            fillPaint.alpha = a(175)
            val bw = pauseR * 0.22f
            val bh = pauseR * 0.8f
            canvas.drawRect(pauseX - bw * 1.7f, pauseY - bh / 2f, pauseX - bw * 0.5f, pauseY + bh / 2f, fillPaint)
            canvas.drawRect(pauseX + bw * 0.5f, pauseY - bh / 2f, pauseX + bw * 1.7f, pauseY + bh / 2f, fillPaint)
        }

        // Start, Esc
        val rad = escRect.height() / 2f
        textPaint.textSize = 0.045f * unit * InputPrefs.scale
        val fm2 = textPaint.fontMetrics
        val textDy2 = -(fm2.ascent + fm2.descent) / 2f
        fillPaint.alpha = a(if (held[Act.ESC]) 130 else 34)
        canvas.drawRoundRect(escRect, rad, rad, fillPaint)
        canvas.drawRoundRect(escRect, rad, rad, ringPaint)
        canvas.drawText("ESC", escRect.centerX(), escRect.centerY() + textDy2, textPaint)
        fillPaint.alpha = a(if (held[Act.START]) 130 else 34)
        canvas.drawRoundRect(startRect, rad, rad, fillPaint)
        canvas.drawRoundRect(startRect, rad, rad, ringPaint)
        canvas.drawText("START", startRect.centerX(), startRect.centerY() + textDy2, textPaint)

        if (editing) {
            canvas.drawCircle(homeDpadX, homeDpadY, dpadR * 1.05f, editPaint)
            val fl = faceX - faceStep - btnR
            val fr = faceX + faceStep + btnR
            val ft = faceY - faceStep / 2f - btnR
            val fb = faceY + faceStep / 2f + btnR
            canvas.drawRoundRect(fl, ft, fr, fb, btnR, btnR, editPaint)
            canvas.drawRoundRect(escRect, rad, rad, editPaint)
            canvas.drawRoundRect(startRect, rad, rad, editPaint)
            for (k in 0 until InputPrefs.extraCount) canvas.drawCircle(exCx[k], exCy[k], exR[k] * 1.1f, editPaint)
            textPaint.textSize = 0.05f * unit
            textPaint.alpha = 230
            canvas.drawText("Layout: drag the groups; tap the round button to save", width / 2f, height * 0.5f, textPaint)
        }
    }

    private fun drawToggle(canvas: Canvas) {
        // round button: show/hide (tap), edit the layout (long press); very faint while the controls are hidden
        ringPaint.alpha = a(if (shown) 90 else 55)
        canvas.drawCircle(toggleX, toggleY, toggleR, ringPaint)
        fillPaint.alpha = a(if (shown) 110 else 55)
        canvas.drawCircle(toggleX, toggleY, toggleR * 0.35f, fillPaint)
        if (shown) {
            // which player the controls drive
            val r = toggleR * 1.15f
            ringPaint.alpha = a(90)
            canvas.drawCircle(playerX, toggleY, r, ringPaint)
            textPaint.alpha = a(190)
            textPaint.textSize = 0.04f * unit
            val fm = textPaint.fontMetrics
            canvas.drawText("P" + (InputPrefs.overlayPlayer + 1), playerX, toggleY - (fm.ascent + fm.descent) / 2f, textPaint)
        }
        ringPaint.alpha = a(90)
    }

    // ---- touch -> keys ----------------------------------------------------------------------------------------

    private fun hitToggle(x: Float, y: Float): Boolean = hypot(x - toggleX, y - toggleY) <= toggleR * 1.8f
    private fun hitPlayer(x: Float, y: Float): Boolean = hypot(x - playerX, y - toggleY) <= toggleR * 1.8f
    private fun hitPause(x: Float, y: Float): Boolean = InputPrefs.pauseButton && hypot(x - pauseX, y - pauseY) <= pauseR * 1.5f

    /** Which input (Act.A..Act.Z, Act.START, Act.ESC) is under the point, or -1. */
    private fun hitButton(x: Float, y: Float): Int {
        var bestEx = -1
        var bestExD = Float.MAX_VALUE
        for (k in 0 until InputPrefs.extraCount) {
            val d = hypot(x - exCx[k], y - exCy[k])
            if (d <= exR[k] * 1.25f && d < bestExD) {
                bestExD = d
                bestEx = k
            }
        }
        if (bestEx >= 0) return EXTRA_BASE + bestEx
        var best = -1
        var bestD = btnR * 1.25f
        for (i in 0 until 6) {
            val d = hypot(x - btnX[i], y - btnY[i])
            if (d <= bestD) {
                bestD = d
                best = Act.A + i
            }
        }
        if (best >= 0) return best
        val pad = 0.02f * unit
        if (x >= startRect.left - pad && x <= startRect.right + pad && y >= startRect.top - pad && y <= startRect.bottom + pad) return Act.START
        if (x >= escRect.left - pad && x <= escRect.right + pad && y >= escRect.top - pad && y <= escRect.bottom + pad) return Act.ESC
        return -1
    }

    /** Edit mode: which layout group is under the point, or -1. */
    private fun hitGroup(x: Float, y: Float): Int {
        if (hypot(x - homeDpadX, y - homeDpadY) <= dpadR * 1.2f) return InputPrefs.G_DPAD
        val k = hitButton(x, y)
        if (k >= EXTRA_BASE) return k           // an extra button is its own group
        if (k == Act.START) return InputPrefs.G_START
        if (k == Act.ESC) return InputPrefs.G_ESC
        if (abs(x - faceX) <= faceStep + btnR * 1.2f && abs(y - faceY) <= faceStep / 2f + btnR * 1.2f) return InputPrefs.G_FACE
        return -1
    }

    private fun claim(id: Int, x: Float, y: Float) {
        if (id < 0 || id >= MAX_POINTERS) return
        lastX[id] = x
        lastY[id] = y
        if (hitToggle(x, y)) {
            owner[id] = OWN_TOGGLE
            toggleLong = false
            removeCallbacks(longPress)
            postDelayed(longPress, LONG_PRESS_MS)
            return
        }
        if (editing) {
            val g = hitGroup(x, y)
            owner[id] = if (g >= 0) OWN_DRAG else OWN_INERT
            dragGroup[id] = g
            return
        }
        if (!shown) {
            owner[id] = OWN_INERT
            return
        }
        if (hitPlayer(x, y)) {
            owner[id] = OWN_PLAYER
            return
        }
        if (hitPause(x, y)) {
            owner[id] = OWN_PAUSE
            return
        }
        val inDpadZone = hypot(x - homeDpadX, y - homeDpadY) <= dpadR * 1.45f
        owner[id] = when {
            !heldDpad() && inDpadZone -> OWN_DPAD
            hitButton(x, y) >= 0 -> OWN_BUTTON
            else -> OWN_INERT
        }
    }

    /** A finger that owned something went up. */
    private fun finish(id: Int) {
        if (id < 0 || id >= MAX_POINTERS) return
        when (owner[id]) {
            OWN_TOGGLE -> {
                removeCallbacks(longPress)
                if (!toggleLong) {
                    if (editing) setEditing(false) else setShown(!shown)
                }
            }
            OWN_PAUSE -> {
                releaseAll()
                PauseControl.toggle()
            }
            OWN_PLAYER -> {
                releaseAll()
                InputPrefs.overlayPlayer = 1 - InputPrefs.overlayPlayer
                InputPrefs.save()
                Log.i(TAG, "overlay drives player " + (InputPrefs.overlayPlayer + 1))
                invalidate()
            }
        }
        owner[id] = OWN_NONE
        dragGroup[id] = -1
    }

    /** A gamepad is connected: the touch controls hide (the round button still brings them back); gone: they show again. */
    fun setPadPresent(present: Boolean) {
        if (editing) return
        if (shown == !present) return
        setShown(!present)
    }

    private fun setShown(v: Boolean) {
        shown = v
        releaseAll()
        Log.i(TAG, "controls " + (if (v) "shown" else "hidden"))
        invalidate()
    }

    private fun setEditing(v: Boolean) {
        releaseAll()
        editing = v
        if (v) {
            shown = true
        } else {
            InputPrefs.save()
        }
        Log.i(TAG, "layout editing " + (if (v) "on" else "off and saved"))
        invalidate()
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        val action = e.actionMasked
        var skip = -1
        when (action) {
            MotionEvent.ACTION_DOWN -> {
                java.util.Arrays.fill(owner, OWN_NONE)
                requestUnbufferedDispatch(e)     // deliver touches without waiting for the next frame (lower latency)
                if (!anyKeyHeld()) KeyMap.refresh(null)     // the engine's key configuration may have changed mugen.cfg
                claim(e.getPointerId(0), e.getX(0), e.getY(0))
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                val i = e.actionIndex
                claim(e.getPointerId(i), e.getX(i), e.getY(i))
            }
            MotionEvent.ACTION_POINTER_UP -> {
                val i = e.actionIndex
                finish(e.getPointerId(i))
                skip = i
            }
            MotionEvent.ACTION_UP -> {
                for (i in 0 until e.pointerCount) finish(e.getPointerId(i))
                java.util.Arrays.fill(owner, OWN_NONE)
                skip = e.actionIndex
            }
            MotionEvent.ACTION_CANCEL -> {
                removeCallbacks(longPress)
                releaseAll()
                return true
            }
            MotionEvent.ACTION_MOVE -> if (editing) dragGroups(e)
        }
        rebuild(e, skip)
        return true
    }

    private fun anyKeyHeld(): Boolean {
        for (b in held) if (b) return true
        return false
    }

    /** Edit mode: moves the groups under the fingers that grabbed them. */
    private fun dragGroups(e: MotionEvent) {
        var moved = false
        for (i in 0 until e.pointerCount) {
            val id = e.getPointerId(i)
            if (id < 0 || id >= MAX_POINTERS || owner[id] != OWN_DRAG) continue
            val g = dragGroup[id]
            if (g < 0) continue
            val dx = e.getX(i) - lastX[id]
            val dy = e.getY(i) - lastY[id]
            lastX[id] = e.getX(i)
            lastY[id] = e.getY(i)
            if (g >= EXTRA_BASE) {
                val x = g - EXTRA_BASE
                InputPrefs.exOffX[x] = (InputPrefs.exOffX[x] + dx / width).coerceIn(-1f, 1f)
                InputPrefs.exOffY[x] = (InputPrefs.exOffY[x] + dy / height).coerceIn(-1f, 1f)
            } else {
                InputPrefs.offX[g] = (InputPrefs.offX[g] + dx / width).coerceIn(-1f, 1f)
                InputPrefs.offY[g] = (InputPrefs.offY[g] + dy / height).coerceIn(-1f, 1f)
            }
            moved = true
        }
        if (moved) {
            layout()
            invalidate()
        }
    }

    /** Recomputes the wanted keys from every finger still down (except `skip`, the one that just went up). */
    private fun rebuild(e: MotionEvent, skip: Int) {
        java.util.Arrays.fill(want, false)
        java.util.Arrays.fill(exWant, false)
        if (shown && !editing) {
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
                        if (k >= EXTRA_BASE) {
                            // an extra button / macro: all its actions at once
                            val x2 = k - EXTRA_BASE
                            exWant[x2] = true
                            for (b in 0 until InputPrefs.EXTRA_ACTS) {
                                if ((InputPrefs.exMask[x2] and (1 shl b)) != 0) want[b] = true
                            }
                        } else if (k >= 0) {
                            want[k] = true
                        }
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
        if (nx > t) want[Act.RIGHT] = true
        if (nx < -t) want[Act.LEFT] = true
        if (ny > t) want[Act.DOWN] = true
        if (ny < -t) want[Act.UP] = true
    }

    /** Sends the difference between `want` and `held` (releases first, so left->right never has both down). */
    private fun apply() {
        var changed = false
        for (k in 0 until InputPrefs.MAX_EXTRA) {
            if (exDown[k] != exWant[k]) {
                // P17 (D-095): an extra button of a debug shortcut fires once when it goes down
                if (exWant[k] && k < InputPrefs.extraCount && InputPrefs.exDbg[k] >= 0) {
                    DebugShortcuts.byId(InputPrefs.exDbg[k])?.let { DebugShortcuts.fire(it) }
                }
                exDown[k] = exWant[k]
                changed = true
            }
        }
        val keys = KeyMap.keys[InputPrefs.overlayPlayer]
        for (i in 0 until Act.COUNT) {
            if (held[i] && !want[i]) {
                held[i] = false
                changed = true
                KeyInjector.release(heldCode[i])
            }
        }
        for (i in 0 until Act.COUNT) {
            if (!held[i] && want[i]) {
                held[i] = true
                changed = true
                heldCode[i] = keys[i]
                KeyInjector.press(keys[i])
            }
        }
        if (changed) invalidate()
    }

    /** Lets go of everything: pause, focus loss, cancel, resize, controls hidden, view detached. */
    fun releaseAll() {
        removeCallbacks(longPress)
        java.util.Arrays.fill(owner, OWN_NONE)
        java.util.Arrays.fill(want, false)
        java.util.Arrays.fill(exWant, false)
        apply()
        if (dpadX != homeDpadX || dpadY != homeDpadY) {
            dpadX = homeDpadX
            dpadY = homeDpadY
            buildArrows()
            invalidate()
        }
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
