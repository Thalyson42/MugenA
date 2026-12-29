package io.github.thalyson42.mugen

import android.app.Activity
import android.app.AlertDialog
import android.os.Looper
import android.text.InputFilter
import android.text.InputType
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/** JNI entry points of libmugen.so (P1: library versions; P3a: platform layer). */
object Native {
    init {
        System.loadLibrary("mugen")
    }

    /** The activity in the foreground, if any; set by MainActivity. The error dialog needs one. */
    @Volatile
    @JvmField
    var activity: Activity? = null

    /** Versions of the statically linked libraries, one per line. */
    @JvmStatic
    external fun libraryVersions(): String

    /**
     * D-005: makes [dataDir] the data directory of the engine (it becomes the current directory, so "data/mugen.cfg"
     * and mugen.log are relative to it), sends the engine's stdout/stderr to logcat and installs the error dialog.
     */
    @JvmStatic
    external fun initPlatform(dataDir: String): Boolean

    /**
     * Runs the P3a self-test of the platform layer; returns its report. [altDir] is a case-sensitive folder (the app's
     * cache) for the path-resolution checks, because the emulated external storage ignores case itself.
     * Takes about 3 s: call it off the UI thread.
     */
    @JvmStatic
    external fun platformSelfTest(altDir: String): String

    /** P3b M2: what the next SDL_main runs: 0 = the engine, 1 = the SDL 1.2 mode test of M1b. Set it before starting [MugenActivity]. */
    @JvmStatic
    external fun setStartMode(mode: Int)

    /** P17 (D-095): the engine's state for the pause menu: bit 0 a fight is running, 1 paused, 2 debug keys allowed, 3 console open, 4 training menu active. */
    @JvmStatic
    external fun fightFlags(): Int

    /** P17 (D-095): the app's "allow debug keys" switch: the debug shortcuts work as with [Debug] AllowDebugKeys = 1. */
    @JvmStatic
    external fun setDebugForce(on: Boolean)

    /** P13b (D-072): gamepads connected now; the engine thread asks for it (Options > Input Config). */
    @JvmStatic
    fun padCount(): Int {
        var n = 0
        for (id in android.view.InputDevice.getDeviceIds()) {
            val d = android.view.InputDevice.getDevice(id) ?: continue
            if (!d.isVirtual && GamepadInput.isPad(d.sources)) n++
        }
        return n
    }

    /**
     * P13b (D-072, D-073): the engine's Options open the app's Controls screen over the game: [mode] 1 = only the touch controls
     * ("Touch Config"), 2 = only the gamepad ("Joystick Config"), see [ControlsActivity].
     */
    @JvmStatic
    fun openControls(mode: Int) {
        val act = activity ?: return
        act.runOnUiThread {
            try {
                act.startActivity(android.content.Intent(act, ControlsActivity::class.java).putExtra(ControlsActivity.EXTRA_MODE, mode))
            } catch (e: Exception) {
                android.util.Log.w("mugen-input", "cannot open the controls screen: $e")
            }
        }
    }

    /** Logical Act bits, independent of the SDL keyboard layout. -1 releases the device slot. */
    @JvmStatic
    external fun padState(player: Int, mask: Int)
    @JvmStatic external fun touchState(player: Int, mask: Int)

    /** Called on the SDL thread. A negative slot reads, the slot after R3 resets the map. */
    @JvmStatic
    fun padMenu(player: Int, slot: Int, choice: Int): Array<String> {
        if (slot == PadBindings.codes.size) PadBindings.reset(player)
        else if (slot >= 0) PadBindings.bind(player, slot, choice)
        return (PadBindings.codes.map { Commands.description(PadBindings.action(player, it)) } +
            PadBindings.choices.map(Commands::description)).toTypedArray()
    }

    // SDL must keep pumping lifecycle events while the Android IME has focus.
    @Volatile private var onlineResult: String? = ""

    @JvmStatic
    fun onlineEntry(kind: Int, initial: String): String? {
        if (kind == 0) return onlineResult
        val act = activity ?: return ""
        val prefs = act.getSharedPreferences("online", Activity.MODE_PRIVATE)
        if (kind == 5) return prefs.getString("playerName", "PLAYER NAME")
        val labels = arrayOf("", "Player Name", "Host IPv4", "UDP Port", "Lobby Code")
        if (kind !in 1..4) return ""
        onlineResult = null
        act.runOnUiThread {
            try {
                var result = ""
                val field = EditText(act).apply {
                    setSingleLine()
                    imeOptions = EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI
                    inputType = when (kind) {
                        1 -> InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                        2 -> InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
                        else -> InputType.TYPE_CLASS_NUMBER
                    }
                    filters = arrayOf(InputFilter.LengthFilter(intArrayOf(0, 16, 15, 5, 8)[kind]))
                    setText(initial)
                    selectAll()
                }
                val dialog = AlertDialog.Builder(act, android.R.style.Theme_Material_Dialog_Alert)
                    .setTitle(labels[kind])
                    .setView(field)
                    .setPositiveButton("OK", null)
                    .setNegativeButton("Cancel", null)
                    .setOnDismissListener { onlineResult = result }
                    .create()
                dialog.setOnShowListener {
                    val ok = dialog.getButton(AlertDialog.BUTTON_POSITIVE)
                    ok.setOnClickListener {
                        val text = field.text.toString().trim()
                        val error = when (kind) {
                            1 -> if (!text.matches(Regex("[a-zA-Z0-9 .-]{1,16}")) ||
                                text.none { it.isLetterOrDigit() }) "Use letters, numbers, spaces, dots or dashes" else null
                            2 -> {
                                val parts = text.split('.')
                                if (parts.size != 4 || parts.first().toIntOrNull() !in 1..223 ||
                                    parts.any { it.toIntOrNull() !in 0..255 || it.toInt().toString() != it })
                                    "Enter a valid IPv4 address" else null
                            }
                            3 -> if (text.toIntOrNull() !in 1..65535) "Use a port from 1 to 65535" else null
                            else -> if (!text.matches(Regex("[0-9]{8}"))) "Enter all eight digits" else null
                        }
                        if (error != null) field.error = error else {
                            if (kind == 1) prefs.edit().putString("playerName", text).apply()
                            result = text
                            dialog.dismiss()
                        }
                    }
                    field.setOnEditorActionListener { _, action, _ ->
                        if (action == EditorInfo.IME_ACTION_DONE) ok.performClick() else false
                    }
                    field.requestFocus()
                    field.post { (act.getSystemService(Activity.INPUT_METHOD_SERVICE) as InputMethodManager)
                        .showSoftInput(field, InputMethodManager.SHOW_IMPLICIT) }
                }
                dialog.window?.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE)
                dialog.show()
            } catch (e: Exception) {
                onlineResult = ""
                android.util.Log.w("mugen-input", "Cannot open online entry", e)
            }
        }
        return null
    }


    /** D-079: the app's version name, for the engine's About screen. */
    @JvmStatic
    fun versionName(): String {
        val a = activity ?: return "?"
        return try { a.packageManager.getPackageInfo(a.packageName, 0).versionName ?: "?" } catch (e: Exception) { "?" }
    }

    /** P15 (D-078): the engine's "Choose Game Folder": the folder picker over the game; a good folder restarts the app. */
    @JvmStatic
    fun chooseGameFolder() {
        val act = activity ?: return
        act.runOnUiThread {
            try {
                act.startActivity(android.content.Intent(act, FolderPickActivity::class.java))
            } catch (e: Exception) {
                android.util.Log.w("mugen-input", "cannot open the folder picker: $e")
            }
        }
    }

    /** Raises the engine's error screen with a sample text. Call it off the UI thread: it waits for the dialog. */
    @JvmStatic
    external fun testError()

    /**
     * Called from native code (Error_ShowDialog -> Mugen_ShowError) on the engine's thread: shows [text] in a dialog
     * and returns once the user dismisses it, like the modal dialog of the Windows build.
     */
    @JvmStatic
    fun showError(title: String, text: String) {
        val act = activity ?: return
        if (Looper.myLooper() == Looper.getMainLooper()) return   // would deadlock; the text is in logcat already
        val dismissed = CountDownLatch(1)
        act.runOnUiThread {
            try {
                AlertDialog.Builder(act)
                    .setTitle(title)
                    .setMessage(text)
                    .setCancelable(false)
                    .setPositiveButton("OK") { _, _ -> dismissed.countDown() }
                    .show()
            } catch (e: Exception) {
                dismissed.countDown()          // activity finishing: do not block the engine forever
            }
        }
        dismissed.await(10, TimeUnit.MINUTES)
    }
}
