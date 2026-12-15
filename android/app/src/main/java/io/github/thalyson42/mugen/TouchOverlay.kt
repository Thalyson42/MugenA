package io.github.thalyson42.mugen

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.os.Build
import android.view.MotionEvent
import android.view.View
import kotlin.math.hypot
import kotlin.math.min

/** The editor and the live overlay use the same geometry and hit tests. Only the live view injects keys. */
class TouchOverlay(context: Context, private val editor: Boolean = false) : View(context) {
    companion object {
        const val PAD = -2
        const val NONE = -1
        private const val PLAYER = -3
        private const val TOGGLE = -4
        private const val BUTTON = -5
    }

    private val layout get() = InputPrefs.layout
    private val unit get() = min(width, height).toFloat()
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        isFakeBoldText = true
    }
    private val arrow = Path()
    private val owner = IntArray(32) { NONE }
    private val held = IntArray(Act.COUNT) { -1 }
    private val want = BooleanArray(Act.COUNT)
    private val pressed = BooleanArray(TouchLayout.LIMIT + 2)
    private val next = BooleanArray(TouchLayout.LIMIT + 2)
    // Keep menus reachable even with a fight preset that removes A or B.
    // These temporary controls never enter the saved layout or a match.
    private val rescue = mutableListOf<TouchButton>()
    private var menuButtons: List<TouchButton> = emptyList()
    private val buttons get() = if (!editor && rescue.isNotEmpty() && !PauseControl.inFight())
        menuButtons else layout.buttons
    private var shown = true
    private val openEditor = Runnable {
        releaseAll()
        Native.openControls(ControlsActivity.MODE_TOUCH)
    }

    var selected = NONE
        private set
    var onSelection: (Int) -> Unit = {}
    private var dx = 0f
    private var dy = 0f
    private fun x(value: Float, radius: Float) = (value*width).coerceIn(radius, width-radius)
    private fun y(value: Float, radius: Float) = (value*height).coerceIn(radius, height-radius)
    private val padR get() = layout.padRadius*unit
    private val padX get() = x(layout.padX, padR)
    private val padY get() = y(layout.padY, padR)

    fun select(index: Int) {
        selected = index
        onSelection(index)
        invalidate()
    }

    fun reloadPrefs() {
        releaseAll()
        if (editor) select(NONE) else {
            rescue.clear()
            for (id in Act.A..Act.B) {
                if (layout.buttons.none { it.actions.singleOrNull() == id }) {
                    rescue.add(TouchButton(if (id == Act.A) .46f else .54f, .12f, .06f, listOf(id)))
                }
            }
            menuButtons = layout.buttons + rescue
        }
        invalidate()
    }

    fun setPadPresent(present: Boolean) {
        if (shown == !present || editor) return
        shown = !present
        releaseAll()
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        releaseAll()
        if (Build.VERSION.SDK_INT >= 29 && unit > 0) {
            systemGestureExclusionRects = listOf(Rect(0, 0, w, h))
        }
    }

    private fun style(alpha: Int, stroke: Boolean = false, highlight: Boolean = false) {
        paint.color = if (highlight) 0xffffbf32.toInt() else Color.WHITE
        paint.alpha = if (highlight) 255 else (alpha * layout.opacity).toInt().coerceIn(0,255)
        paint.style = if (stroke) Paint.Style.STROKE else Paint.Style.FILL
        paint.strokeWidth = unit * if (highlight) .009f else .006f
    }

    private fun button(c: Canvas, x: Float, y: Float, r: Float, label: String, down: Boolean, focus: Boolean) {
        style(if (down) 145 else 34)
        c.drawCircle(x,y,r,paint)
        style(110, true, focus)
        c.drawCircle(x,y,r,paint)
        style(205)
        paint.textSize = r * .86f
        paint.textSize *= min(1f, r*1.67f/paint.measureText(label).coerceAtLeast(1f))
        c.drawText(label,x,y-(paint.ascent()+paint.descent())/2,paint)
    }

    override fun onDraw(canvas: Canvas) {
        val u = unit
        style(if (shown) 95 else 65,true)
        canvas.drawCircle(.125f*u,.10f*u,.045f*u,paint)
        style(110)
        canvas.drawCircle(.125f*u,.10f*u,.015f*u,paint)
        if (!shown) return
        button(canvas,.246f*u,.10f*u,.05f*u,"P${InputPrefs.overlayPlayer+1}",false,false)
        style(34)
        canvas.drawCircle(padX,padY,padR,paint)
        style(110,true,selected == PAD)
        canvas.drawCircle(padX,padY,padR,paint)
        canvas.save()
        canvas.translate(padX,padY)
        arrow.reset()
        arrow.moveTo(0f,-.62f*padR)
        arrow.lineTo(-.17f*padR,-.34f*padR)
        arrow.lineTo(.17f*padR,-.34f*padR)
        arrow.close()
        for (d in intArrayOf(Act.UP,Act.RIGHT,Act.DOWN,Act.LEFT)) {
            style(if (held[d]>=0) 190 else 78)
            canvas.drawPath(arrow,paint)
            canvas.rotate(90f)
        }
        canvas.restore()
        if (!editor && rescue.isNotEmpty()) postInvalidateDelayed(250)
        buttons.forEachIndexed { i,b ->
            val r = b.radius*u
            button(canvas,x(b.x,r),y(b.y,r),r,b.text(),pressed[i],selected==i)
        }
    }

    private fun hit(px: Float, py: Float, list: List<TouchButton> = buttons): Int {
        var best = NONE
        var distance = Float.MAX_VALUE
        for (i in list.indices.reversed()) {
            val b = list[i]
            val r = b.radius*unit
            val d = hypot(px-x(b.x,r),py-y(b.y,r))
            if (d <= 1.15f*r && d < distance) {
                best = i
                distance = d
            }
        }
        return best
    }

    private fun edit(e: MotionEvent) {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                val i = hit(e.x,e.y)
                if (i >= 0) {
                    val b = layout.buttons[i]
                    dx = x(b.x,b.radius*unit)-e.x
                    dy = y(b.y,b.radius*unit)-e.y
                    select(i)
                } else if (hypot(e.x-padX,e.y-padY) <= padR) {
                    dx = padX-e.x
                    dy = padY-e.y
                    select(PAD)
                } else select(NONE)
            }
            MotionEvent.ACTION_MOVE -> {
                val b = layout.buttons.getOrNull(selected)
                val r = (b?.radius ?: layout.padRadius)*unit
                val x = (e.x+dx).coerceIn(r,width-r)/width
                val y = (e.y+dy).coerceIn(r,height-r)/height
                if (b != null) {
                    b.x = x
                    b.y = y
                } else if (selected == PAD) {
                    layout.padX = x
                    layout.padY = y
                }
                invalidate()
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> InputPrefs.save()
        }
    }

    private fun claim(px: Float, py: Float): Int {
        if (hypot(px-.125f*unit,py-.10f*unit) <= .058f*unit) {
            postDelayed(openEditor,650)
            return TOGGLE
        }
        if (!shown) return NONE
        if (hit(px,py) >= 0) return BUTTON
        if (hypot(px-.246f*unit,py-.10f*unit) <= .058f*unit) return PLAYER
        if (PAD !in owner && hypot(px-padX,py-padY) < 1.35f*padR) return PAD
        return NONE
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (editor) {
            edit(e)
            return true
        }
        val index = e.actionIndex
        val id = e.getPointerId(index)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                if (e.actionMasked == MotionEvent.ACTION_DOWN) {
                    requestUnbufferedDispatch(e)
                    KeyMap.refresh(null)
                }
                owner[id] = claim(e.getX(index),e.getY(index))
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                when (owner[id]) {
                    TOGGLE -> {
                        shown = !shown
                        releaseAll()
                    }
                    PLAYER -> {
                        releaseAll()
                        InputPrefs.overlayPlayer = 1 - InputPrefs.overlayPlayer
                        InputPrefs.save()
                    }
                }
                owner[id] = NONE
            }
            MotionEvent.ACTION_CANCEL -> {
                releaseAll()
                return true
            }
        }
        val list = buttons
        next.fill(false)
        want.fill(false)
        for (i in 0 until e.pointerCount) {
            val px = e.getX(i)
            val py = e.getY(i)
            when (owner[e.getPointerId(i)]) {
                PAD -> {
                    val x = px-padX
                    val y = py-padY
                    val d = hypot(x,y)
                    if (d < padR*.22f) continue
                    want[Act.LEFT] = want[Act.LEFT] || x < -.38f*d
                    want[Act.RIGHT] = want[Act.RIGHT] || x > .38f*d
                    want[Act.UP] = want[Act.UP] || y < -.38f*d
                    want[Act.DOWN] = want[Act.DOWN] || y > .38f*d
                }
                BUTTON -> {
                    val k = hit(px,py,list)
                    if (k < 0) continue
                    next[k] = true
                    for (a in list[k].actions) if (a < Act.COUNT) want[a] = true
                }
            }
        }
        val keys = KeyMap.keys[InputPrefs.overlayPlayer]
        for (i in held.indices) if (!want[i] && held[i] >= 0) {
            KeyInjector.release(held[i])
            held[i] = -1
        }
        for (i in held.indices) if (want[i] && held[i] < 0) {
            held[i] = keys[i]
            KeyInjector.press(keys[i])
        }
        for (i in list.indices) {
            val fire = next[i] && !pressed[i]
            pressed[i] = next[i]
            if (fire) {
                val cmd = list[i].actions.first()
                if (cmd >= Commands.PAUSE) Commands.trigger(cmd)
            }
        }
        invalidate()
        return true
    }

    fun releaseAll() {
        removeCallbacks(openEditor)
        owner.fill(NONE)
        pressed.fill(false)
        for (code in held) if (code >= 0) KeyInjector.release(code)
        held.fill(-1)
        invalidate()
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
