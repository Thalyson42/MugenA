package io.github.thalyson42.mugen

import android.content.Context
import android.content.SharedPreferences

object InputPrefs {
    private var sp: SharedPreferences? = null
    var layout = TouchLayout()
    var preset = ""
    private var presetFolder = ""
    var overlayPlayer = 0
    var pauseMenu = true
    var debugForce = false

    fun load(context: Context) {
        val p = context.applicationContext.getSharedPreferences("mugen-input", Context.MODE_PRIVATE)
        sp = p
        overlayPlayer = p.getInt("player", 0).coerceIn(0, 1)
        pauseMenu = p.getBoolean("pausemenu", true)
        debugForce = p.getBoolean("dbgforce", false)
        PadBindings.load(p)
        presetFolder = GameFolder.current(context).absolutePath
        preset = if (p.getString("presetFolder", "") == presetFolder) p.getString("preset", "").orEmpty() else ""
        layout = p.getString("touchLayout", null)?.let { runCatching { TouchLayout.decode(it) }.getOrNull() }
            ?: TouchLayout.fromLegacy(p)
    }

    fun save() {
        sp?.edit()?.putInt("player", overlayPlayer)?.putBoolean("pausemenu", pauseMenu)
            ?.putBoolean("dbgforce", debugForce)?.putString("touchLayout", layout.encode())
            ?.putString("preset", preset)?.putString("presetFolder", presetFolder)?.apply()
    }
}
