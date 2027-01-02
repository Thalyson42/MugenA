package io.github.thalyson42.mugen

import android.content.Context
import android.graphics.BitmapFactory
import android.graphics.BitmapShader
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.RadialGradient
import android.graphics.Shader
import android.graphics.Typeface
import android.view.Gravity
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import kotlin.math.roundToInt

/** The Espelho launcher is only inflated when the game's folder needs attention. */
internal class LauncherView(context: Context) : FrameLayout(context) {
    private fun dp(value: Int) = (value * resources.displayMetrics.density).roundToInt()
    private val glass = Typeface.createFromAsset(context.assets, "glass.ttf")
    private val comic = BitmapFactory.decodeResource(resources, R.drawable.launcher_comic)
    private val tile = BitmapShader(comic, Shader.TileMode.REPEAT, Shader.TileMode.REPEAT)
    private val backdrop = Paint(Paint.FILTER_BITMAP_FLAG).apply { shader = tile }
    private val wide = resources.configuration.run { screenWidthDp >= 560 && screenHeightDp < 540 }
    private val heading = TextView(context).apply {
        typeface = glass
        textSize = 28f
        gravity = Gravity.CENTER
        setTextColor(0xffe4f8ff.toInt())
        setShadowLayer(dp(2).toFloat(), 0f, dp(3).toFloat(), 0xff03091a.toInt())
    }
    private val message = TextView(context).apply {
        gravity = Gravity.CENTER
        setTextColor(0xfff2f9ff.toInt())
        setShadowLayer(dp(2).toFloat(), 0f, 1f, 0xff03091a.toInt())
        textSize = 16f
        setLineSpacing(dp(2).toFloat(), 1f)
        accessibilityLiveRegion = ACCESSIBILITY_LIVE_REGION_POLITE
    }
    private val detail = TextView(context).apply {
        gravity = Gravity.CENTER
        setTypeface(Typeface.DEFAULT, Typeface.BOLD)
        setTextColor(0xff88e6ff.toInt())
        setShadowLayer(dp(2).toFloat(), 0f, 1f, 0xff03091a.toInt())
        textSize = if (wide) 14f else 15f
    }
    private val folder = ImageView(context).apply { setImageResource(R.drawable.launcher_folder) }
    private val progress = ProgressBar(context)
    val primary = actionButton(true)
    val secondary = actionButton(false)
    val diagnostics = actionButton(false).apply {
        text = "Diagnostics"
        visibility = if (BuildConfig.MUGEN_DIAG) VISIBLE else GONE
    }

    init {
        setWillNotDraw(false)
        val corner = dp(148)
        for (top in listOf(true, false)) {
            val image = ImageView(context).apply {
                setImageResource(R.drawable.launcher_corner)
                rotation = if (top) 0f else 180f
            }
            val position = if (top) Gravity.TOP or Gravity.LEFT else Gravity.BOTTOM or Gravity.RIGHT
            addView(image, LayoutParams(corner, dp(110), position))
        }
        val logo = ImageView(context).apply {
            setImageResource(R.drawable.launcher_mugena)
            contentDescription = "MugenA"
            adjustViewBounds = true
            maxWidth = dp(320)
        }
        val emblem = FrameLayout(context).apply {
            addView(folder, LayoutParams(dp(80), dp(64), Gravity.CENTER))
            addView(progress, LayoutParams(dp(44), dp(44), Gravity.CENTER))
        }
        val controls = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            val vertical = dp(if (wide) 12 else 26)
            setPadding(dp(14), vertical, dp(14), vertical)
            addView(emblem, MATCH_PARENT, dp(if (wide) 48 else 68))
            addView(heading, row(9))
            addView(message, row(8, 18))
            addView(detail, row(5, if (wide) 20 else 12))
            addView(primary, row(if (wide) 12 else 22))
            addView(secondary, row(5, 12))
            addView(diagnostics, row(5, 12))
        }
        val mirror = object : FrameLayout(context) {
            private val frame = resources.getDrawable(R.drawable.launcher_mirror, context.theme)
            private val shade = Paint()
            override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
                val width = MeasureSpec.getSize(widthMeasureSpec)
                minimumHeight = if (wide) minOf(width, dp(300)) else width
                super.onMeasure(widthMeasureSpec, heightMeasureSpec)
            }
            override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
                // The sprite includes flying shards around the rim, which occupies 69% of it.
                val diameter = minOf(w, h)
                val size = (diameter * 1.36f).roundToInt()
                frame.setBounds((w - size) / 2, (h - size) / 2, (w + size) / 2, (h + size) / 2)
                shade.shader = RadialGradient(w / 2f, h / 2f, diameter * .46f,
                    intArrayOf(0xf006142c.toInt(), 0xdf06142c.toInt(), 0x0006142c),
                    floatArrayOf(0f, .69f, 1f), Shader.TileMode.CLAMP)
            }
            override fun onDraw(canvas: Canvas) {
                frame.draw(canvas)
                canvas.drawPaint(shade)
            }
        }.apply {
            setWillNotDraw(false)
            addView(controls, LayoutParams(MATCH_PARENT, WRAP_CONTENT, Gravity.CENTER))
        }
        val content = LinearLayout(context).apply {
            gravity = Gravity.CENTER
            if (wide) {
                orientation = LinearLayout.HORIZONTAL
                addView(logo, LinearLayout.LayoutParams(0, WRAP_CONTENT, 2f).apply {
                    setMargins(dp(16), 0, dp(12), 0)
                })
                addView(mirror, LinearLayout.LayoutParams(0, WRAP_CONTENT, 3f))
            } else {
                orientation = LinearLayout.VERTICAL
                setPadding(0, dp(42), 0, dp(50))
                addView(logo, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply {
                    setMargins(dp(32), 0, dp(32), dp(24))
                })
                addView(mirror, MATCH_PARENT, WRAP_CONTENT)
            }
        }
        val scroll = object : ScrollView(context) {
            override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
                val width = minOf(MeasureSpec.getSize(widthMeasureSpec), dp(if (wide) 700 else 456))
                super.onMeasure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY), heightMeasureSpec)
            }
        }.apply {
            isFillViewport = true
            isVerticalScrollBarEnabled = false
            overScrollMode = OVER_SCROLL_IF_CONTENT_SCROLLS
            addView(content, LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        }
        fitsSystemWindows = true
        addView(scroll, LayoutParams(MATCH_PARENT, MATCH_PARENT, Gravity.CENTER))
    }

    private fun row(top: Int, inset: Int = 0) = LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).apply {
        setMargins(dp(inset), dp(top), dp(inset), 0)
    }

    private fun actionButton(gold: Boolean) = object : Button(context) {
        private val shard = context.getDrawable(
            if (gold) R.drawable.launcher_shard_gold else R.drawable.launcher_shard_blue
        )!!

        init {
            background = null
            stateListAnimator = null
            typeface = glass
            textLocale = java.util.Locale.ENGLISH
            textSize = if (gold) 22f else 19f
            isAllCaps = true
            letterSpacing = 0f
            gravity = Gravity.CENTER
            minHeight = dp(if (gold) 58 else 50)
            setPadding(dp(26), dp(10), dp(26), dp(12))
            setTextColor(if (gold) 0xff0a1830.toInt() else 0xffe4f8ff.toInt())
            setShadowLayer(1f, 0f, dp(1).toFloat(), if (gold) 0xffffea94.toInt() else 0xff020918.toInt())
        }

        // A nodpi sprite's intrinsic pixel height must not determine the touch target.
        override fun onDraw(canvas: Canvas) {
            shard.setBounds(0, 0, width, height)
            shard.draw(canvas)
            super.onDraw(canvas)
        }

        override fun drawableStateChanged() {
            super.drawableStateChanged()
            scaleX = when {
                isPressed -> .96f
                hasFocus() && !isInTouchMode -> 1.04f
                else -> 1f
            }
            scaleY = scaleX
        }
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        val scale = minOf(w, dp(540)).toFloat() / comic.width
        tile.setLocalMatrix(Matrix().apply { setScale(scale, scale) })
    }

    override fun onDraw(canvas: Canvas) {
        canvas.drawPaint(backdrop)
        canvas.drawColor(0xba071126.toInt())
    }

    fun show(title: String, body: String, info: String, action: String?, changeFolder: Boolean = false) {
        heading.text = title
        message.text = body
        detail.text = info
        detail.visibility = if (info.isEmpty()) GONE else VISIBLE
        folder.visibility = if (action == null) GONE else VISIBLE
        progress.visibility = if (action == null) VISIBLE else GONE
        primary.text = action
        primary.visibility = if (action == null) GONE else VISIBLE
        secondary.text = "Change Folder"
        secondary.visibility = if (changeFolder) VISIBLE else GONE
    }
}
