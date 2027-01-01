package io.github.thalyson42.mugen

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.text.InputFilter
import android.view.Gravity
import android.view.KeyEvent
import android.view.View
import android.view.WindowManager
import android.widget.*
import kotlin.math.roundToInt

/** Shared touch editor and a plain pad picker for motifs without controller artwork. */
class ControlsActivity : Activity() {
    companion object {
        const val EXTRA_MODE = "mode"
        const val MODE_ALL = 0
        const val MODE_TOUCH = 1
        const val MODE_PAD = 2
    }

    private var padPlayer = 0
    private lateinit var preview: TouchOverlay
    private lateinit var tools: LinearLayout
    private lateinit var presets: TouchPresets
    private val layout get() = InputPrefs.layout
    private val current get() = layout.buttons.getOrNull(preview.selected)
    private val mode get() = intent.getIntExtra(EXTRA_MODE, MODE_ALL)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (android.os.Build.VERSION.SDK_INT >= 28) {
            window.attributes = window.attributes.also {
                it.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
            }
        }
        InputPrefs.load(this)
        presets = TouchPresets(GameFolder.current(this))
        if (mode == MODE_TOUCH) editor() else settings()
    }

    @Suppress("DEPRECATION")
    override fun onWindowFocusChanged(focus: Boolean) {
        super.onWindowFocusChanged(focus)
        if (focus) window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
            View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (mode != MODE_TOUCH) {
            val delta = when (event.keyCode) {
                KeyEvent.KEYCODE_BUTTON_C, KeyEvent.KEYCODE_BUTTON_L1 -> -1
                KeyEvent.KEYCODE_BUTTON_Z, KeyEvent.KEYCODE_BUTTON_R1 -> 1
                else -> 0
            }
            if (delta != 0) {
                if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) changePlayer(delta)
                return true
            }
        }
        if (event.keyCode == KeyEvent.KEYCODE_BUTTON_B) {
            if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) finish()
            return true
        }
        if (event.keyCode == KeyEvent.KEYCODE_BUTTON_A && currentFocus != null) {
            if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) currentFocus?.performClick()
            return true
        }
        return super.dispatchKeyEvent(event)
    }

    private fun dialog() = AlertDialog.Builder(this).setOnKeyListener { dialog, code, event ->
        when (code) {
            KeyEvent.KEYCODE_BUTTON_B -> {
                if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) dialog.cancel()
                true
            }
            KeyEvent.KEYCODE_BUTTON_A -> {
                // Use Android's standard ListView/positive/negative button activation.
                (dialog as AlertDialog).window?.superDispatchKeyEvent(
                    KeyEvent(event.action, KeyEvent.KEYCODE_DPAD_CENTER)) == true
            }
            else -> false
        }
    }

    private fun message(text: String) = Toast.makeText(this,text,Toast.LENGTH_SHORT).show()

    private fun action(label: String, fn: () -> Unit) = Button(this).apply {
        text = label
        isAllCaps = false
        textSize = 14f
        setOnClickListener { fn() }
    }

    private fun changePlayer(delta: Int) {
        padPlayer = (padPlayer + delta + PadBindings.PLAYERS) % PadBindings.PLAYERS
        settings()
    }

    private fun settings() {
        val col = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        setContentView(ScrollView(this).apply { addView(col) })
        if (mode == MODE_ALL) {
            col.addView(action("Choose game folder") {
                @Suppress("DEPRECATION")
                startActivityForResult(GameFolder.pickIntent(),1)
            })
            col.addView(action("Touch controls") {
                startActivity(Intent(this,ControlsActivity::class.java).putExtra(EXTRA_MODE,MODE_TOUCH))
            })
        }
        col.addView(TextView(this).apply { text = GamepadInput.describe() })
        col.addView(LinearLayout(this).apply {
            addView(action("C  ◀") { changePlayer(-1) })
            addView(TextView(this@ControlsActivity).apply { text = "   PLAYER ${padPlayer + 1}   " })
            addView(action("▶  Z") { changePlayer(1) })
        })
        PadBindings.codes.forEachIndexed { i,code ->
            val b = Button(this)
            fun refresh() { b.text = PadBindings.names[i] + "   /   " + Commands.label(PadBindings.action(padPlayer, code)) }
            refresh()
            b.setOnClickListener {
                choose(PadBindings.names[i], PadBindings.choices, PadBindings.action(padPlayer, code)) {
                    PadBindings.bind(padPlayer, i,PadBindings.choices.indexOf(it))
                    refresh()
                }
            }
            col.addView(b)
        }
        col.addView(action("Reset joystick") { PadBindings.reset(padPlayer); settings() })
        col.addView(action("Done") { finish() })
    }

    @Deprecated("Activity result")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode,resultCode,data)
        if (requestCode == 1 && resultCode == RESULT_OK) {
            val error = data?.data?.let { GameFolder.onPicked(this,it) }
            if (error != null) message(error) else TouchPresets(GameFolder.current(this)).prepare()
            recreate()
        }
    }

    private fun LinearLayout.tool(label: String, fn: () -> Unit) {
        val button = action(label,fn).apply {
            setPadding(2,0,2,0)
            setTextColor(Color.WHITE)
            maxLines = 2
            textSize = 12f
            if (android.os.Build.VERSION.SDK_INT >= 26) setAutoSizeTextTypeUniformWithConfiguration(8,14,1,android.util.TypedValue.COMPLEX_UNIT_SP)
        }
        addView(button,LinearLayout.LayoutParams(0,-1,1f))
    }

    private fun editor() {
        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.BLACK)
            gravity = Gravity.CENTER_HORIZONTAL
        }
        val top = LinearLayout(this)
        top.tool("Opacity") { slider("Opacity",.3f,2.5f,layout.opacity) { layout.opacity = it } }
        top.tool("Create button") { change(null) }
        top.tool("Reset") {
            dialog().setMessage("Reset all touch controls to their defaults?")
                .setNegativeButton("Cancel",null).setPositiveButton("Reset") { _,_ ->
                    install(TouchLayout.fromLegacy(),"")
                }.show()
        }
        top.tool("Save preset") {
            if (InputPrefs.preset.isBlank()) newPreset() else save(InputPrefs.preset,true)
        }
        top.tool("Save new preset") { newPreset() }
        top.tool("Load preset") { loadPreset() }
        top.tool("Done") { InputPrefs.save(); finish() }
        panel.addView(top,LinearLayout.LayoutParams(-1,0,1f))
        tools = LinearLayout(this).apply { gravity = Gravity.CENTER }
        panel.addView(tools,LinearLayout.LayoutParams(-1,0,1f))
        preview = TouchOverlay(this,true)
        preview.onSelection = { updateTools() }
        // The image, outline and editable buttons share the same viewport.
        val viewport = FrameLayout(this).apply {
            addView(ImageView(context).apply {
                setImageResource(R.drawable.touch_training_stage)
                scaleType = ImageView.ScaleType.CENTER_CROP
                setColorFilter(0x50000000)
                importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_NO
            }, FrameLayout.LayoutParams(-1, -1))
            addView(preview, FrameLayout.LayoutParams(-1, -1))
            foreground = GradientDrawable().apply {
                setColor(Color.TRANSPARENT)
                val stroke = resources.displayMetrics.density.roundToInt().coerceAtLeast(1)
                setStroke(stroke, 0xff769ad0.toInt())
            }
        }
        val area = FrameLayout(this)
        area.addView(viewport, FrameLayout.LayoutParams(-1, -1, Gravity.CENTER))
        area.addOnLayoutChangeListener { _,_,_,_,_,_,_,_,_ ->
            if (panel.height > 0) {
                val w = area.height * panel.width / panel.height
                if (viewport.layoutParams.width != w) {
                    viewport.layoutParams = FrameLayout.LayoutParams(w, -1, Gravity.CENTER)
                }
            }
        }
        panel.addView(area,LinearLayout.LayoutParams(-1,0,7f))
        setContentView(panel)
        updateTools()
    }

    private fun updateTools() {
        tools.removeAllViews()
        val b = current
        if (b == null && preview.selected != TouchOverlay.PAD) {
            tools.addView(TextView(this).apply {
                text = InputPrefs.preset.ifBlank { "Select or drag a button" }
                setTextColor(0xffb4def5.toInt())
                gravity = Gravity.CENTER
                maxLines = 1
            },LinearLayout.LayoutParams(0,-1,2f))
            tools.tool("P${InputPrefs.overlayPlayer+1}") {
                InputPrefs.overlayPlayer = 1 - InputPrefs.overlayPlayer
                changed()
            }
            tools.tool(if (InputPrefs.debugForce) "Debug keys ON" else "Allow debug keys") {
                InputPrefs.debugForce = !InputPrefs.debugForce
                changed()
            }
            return
        }
        tools.tool("Resize") {
            if (b == null) slider("D-pad size",.08f,.4f,layout.padRadius) { layout.padRadius = it }
            else slider("Button size",.03f,.24f,b.radius) { b.radius = it }
        }
        if (b != null) {
            tools.tool("Command") { change(b) }
            tools.tool("Macro") { macro(b) }
            tools.tool("Remove") {
                layout.buttons.removeAt(preview.selected)
                preview.select(TouchOverlay.NONE)
                changed()
            }
        }
        tools.tool("Deselect") { preview.select(TouchOverlay.NONE) }
    }

    private fun changed() {
        InputPrefs.save()
        updateTools()
        preview.invalidate()
    }

    private fun install(newLayout: TouchLayout, name: String) {
        InputPrefs.layout = newLayout
        InputPrefs.preset = name
        preview.reloadPrefs()
        changed()
    }

    private fun slider(title: String, low: Float, high: Float, initial: Float, set: (Float) -> Unit) {
        val bar = SeekBar(this).apply {
            max = 100
            progress = ((initial-low)*100/(high-low)).toInt()
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onStartTrackingTouch(s: SeekBar) {}
                override fun onStopTrackingTouch(s: SeekBar) {}
                override fun onProgressChanged(s: SeekBar, p: Int, user: Boolean) {
                    if (user) { set(low + (high-low)*p/100); preview.invalidate() }
                }
            })
        }
        var confirmed = false
        val dlg = dialog().setTitle(title).setView(bar)
            .setNegativeButton("Cancel",null).setPositiveButton("OK") { _,_ -> confirmed = true; changed() }.create()
        // Keep the edited control visible as the slider moves.
        dlg.window?.apply { setGravity(Gravity.TOP); clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND) }
        dlg.setOnDismissListener { if (!confirmed) { set(initial); preview.invalidate() } }
        dlg.show()
    }

    private fun choose(title: String, ids: List<Int>, initial: Int, accept: (Int) -> Unit) {
        var choice = ids.indexOf(initial).coerceAtLeast(0)
        dialog().setTitle(title)
            .setSingleChoiceItems(ids.map(Commands::description).toTypedArray(),choice) { _,i -> choice = i }
            .setNegativeButton("Cancel",null).setPositiveButton("OK") { _,_ -> accept(ids[choice]) }.show()
    }

    private fun change(b: TouchButton?) {
        if (b == null && layout.buttons.size >= TouchLayout.LIMIT) {
            message("Button limit reached")
            return
        }
        choose(if (b == null) "Create button" else "Change command",Commands.ids,b?.actions?.first() ?: Act.A) {
            if (b == null) {
                layout.buttons.add(TouchButton(.5f,.5f,.075f,listOf(it)))
                preview.select(layout.buttons.lastIndex)
            } else {
                b.actions = listOf(it)
                b.label = ""
            }
            changed()
        }
    }

    private fun macro(b: TouchButton) {
        val flags = BooleanArray(Act.COUNT) { it in b.actions }
        val dlg = dialog().setTitle("Press together")
            .setMultiChoiceItems(Act.NAMES,flags) { _,i,on -> flags[i] = on }
            .setNegativeButton("Cancel",null).setPositiveButton("OK",null).show()
        dlg.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
            val ids = flags.indices.filter { flags[it] }
            if (ids.size < 2) message("Choose at least two commands")
            else {
                b.actions = ids
                b.label = ""
                changed()
                dlg.dismiss()
            }
        }
    }

    private fun newPreset() {
        val field = EditText(this).apply {
            hint = "Preset name"
            setSingleLine()
            filters = arrayOf(InputFilter.LengthFilter(48))
        }
        val dlg = dialog().setTitle("Save new preset").setView(field)
            .setNegativeButton("Cancel",null).setPositiveButton("OK",null).show()
        dlg.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
            val name = field.text.toString().trim()
            when {
                !presets.valid(name) -> field.error = "Enter a valid file name"
                presets.names().any { it.equals(name,true) } -> field.error = "Name already in use"
                save(name,false) -> dlg.dismiss()
            }
        }
    }

    private fun save(name: String, replace: Boolean): Boolean = try {
        presets.save(name,layout,replace)
        InputPrefs.preset = name
        preview.select(TouchOverlay.NONE)
        changed()
        message("Saved $name")
        true
    } catch (_: Exception) {
        message("Could not save preset. Check game folder access.")
        false
    }

    private fun loadPreset() {
        val names = presets.names()
        if (names.isEmpty()) {
            message("No presets in this game folder")
            return
        }
        dialog().setTitle("Load preset").setNegativeButton("Cancel",null)
            .setItems(names.toTypedArray()) { _,i ->
                try { install(presets.load(names[i]),names[i]) }
                catch (_: Exception) { message("Cannot read this preset") }
            }.show()
    }
}
