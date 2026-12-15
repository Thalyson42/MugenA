package io.github.thalyson42.mugen

import android.content.SharedPreferences
import android.view.KeyEvent as Key

/** Stable command IDs in saved layouts. The picker order may change independently. */
object Commands {
    const val OFF = -1
    const val PAUSE = 12
    const val DEBUG = 100
    // Retired IDs remain reserved in existing presets.
    const val OLD_ESC = 11
    const val OLD_CONSOLE = DEBUG + 30
    val ids = Act.NAMES.indices.toList() + PAUSE + DebugShortcuts.ITEMS.map { DEBUG + it.id }
    fun label(id: Int): String = when (id) {
        in Act.NAMES.indices -> Act.NAMES[id]
        PAUSE -> "Pause menu"
        else -> DebugShortcuts.byId(id - DEBUG)?.label ?: "Unassigned"
    }

    fun short(id: Int): String = when (id) {
        PAUSE -> "II"
        in Act.NAMES.indices -> label(id).uppercase()
        else -> DebugShortcuts.byId(id - DEBUG)?.short ?: "?"
    }

    fun description(id: Int): String = DebugShortcuts.byId(id - DEBUG)?.let {
        "${it.label}  (${it.shortcut})"
    } ?: label(id)

    fun trigger(id: Int) {
        if (id == PAUSE) PauseControl.toggle()
        else DebugShortcuts.byId(id - DEBUG)?.let { DebugShortcuts.fire(it) }
    }
}

/** Physical button -> command. Published as a snapshot since the motif runs on SDL's thread. */
object PadBindings {
    // Two columns, matching the buttons of the screenpack controller.
    val codes = listOf(Key.KEYCODE_BUTTON_L2, Key.KEYCODE_BUTTON_L1, Key.KEYCODE_DPAD_UP,
        Key.KEYCODE_DPAD_LEFT, Key.KEYCODE_DPAD_RIGHT, Key.KEYCODE_DPAD_DOWN,
        Key.KEYCODE_BUTTON_SELECT, Key.KEYCODE_BUTTON_THUMBL,
        Key.KEYCODE_BUTTON_R2, Key.KEYCODE_BUTTON_R1, Key.KEYCODE_BUTTON_Y,
        Key.KEYCODE_BUTTON_X, Key.KEYCODE_BUTTON_B, Key.KEYCODE_BUTTON_A,
        Key.KEYCODE_BUTTON_START, Key.KEYCODE_BUTTON_THUMBR)
    val names = listOf("L2","L1","Up","Left","Right","Down","Select","L3",
        "R2","R1","Y","X","B","A","Start","R3")
    val choices = Commands.ids + Commands.OFF
    private val defaults = listOf(Commands.OFF, Act.Z, Act.UP, Act.LEFT, Act.RIGHT, Act.DOWN,
        Commands.OFF, Commands.OFF, Commands.OFF, Act.C, Act.B, Act.A, Act.Y, Act.X, Act.START, Commands.PAUSE)
    private var prefs: SharedPreferences? = null
    @Volatile private var bindings = codes.zip(defaults).toMap()

    @Synchronized fun load(p: SharedPreferences) {
        prefs = p
        val map = codes.zip(defaults).toMap().toMutableMap()
        // Import P10/P17, including nonstandard pad buttons, once.
        for (i in Act.A until Act.COUNT) {
            if (p.contains("pad$i")) {
                map.entries.removeAll { it.value == i }
                val key = p.getInt("pad$i", 0)
                if (key != 0) map[key] = i
            }
        }
        if (p.contains("padpause")) {
            map.entries.removeAll { it.value == Commands.PAUSE }
            val key = p.getInt("padpause", 0)
            if (key != 0 && (map[key] ?: Commands.OFF) == Commands.OFF) map[key] = Commands.PAUSE
        }
        for (code in codes) {
            val id = p.getInt("binding$code", map[code] ?: Commands.OFF)
            map[code] = if (id in choices) id else Commands.OFF
        }
        bindings = map
    }

    fun action(code: Int) = bindings[code] ?: Commands.OFF

    @Synchronized fun bind(slot: Int, choice: Int) {
        val code = codes[slot]
        val id = choices[choice]
        bindings = bindings + (code to id)
        prefs?.edit()?.putInt("binding$code", id)?.apply()
    }

    @Synchronized fun reset() {
        bindings = codes.zip(defaults).toMap()
        prefs?.edit()?.apply {
            for (code in codes) remove("binding$code")
            for (i in Act.A until Act.COUNT) remove("pad$i")
            remove("padpause")
        }?.apply()
    }
}
