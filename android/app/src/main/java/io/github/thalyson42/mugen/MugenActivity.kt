package io.github.thalyson42.mugen

import android.hardware.input.InputManager
import android.content.ComponentCallbacks2
import android.os.Build
import android.os.Bundle
import android.system.Os
import android.util.Log
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.view.ViewGroup
import android.widget.RelativeLayout
import org.libsdl.app.SDLActivity

/**
 * P3b (D-002 (A), D-015): the activity SDL2 needs. SDLActivity loads the native libraries, creates the surface and runs
 * `SDL_main` of libmugen.so on its own thread. Order matters: libSDL2.so first (sdl12-compat finds it with dlopen),
 * then libSDL.so (sdl12-compat, the SDL 1.2 API of the engine), then libmugen.so, whose `SDL_main` is the entry point
 * (SDLActivity takes the LAST name of this list as the main shared object).
 */
class MugenActivity : SDLActivity() {
    private var overlay: TouchOverlay? = null
    private var pauseMenu: PauseMenuView? = null
    private var inputManager: InputManager? = null
    private val deviceListener = object : InputManager.InputDeviceListener {
        override fun onInputDeviceAdded(deviceId: Int) {
            Log.i("mugen-input", "input device added: " + GamepadInput.describe())
            overlay?.post { overlay?.setPadPresent(Native.padCount() > 0) }
        }

        override fun onInputDeviceRemoved(deviceId: Int) {
            GamepadInput.onDeviceRemoved(deviceId)      // frees the slot and releases its keys
            Log.i("mugen-input", "input device removed id=$deviceId")
            overlay?.post { overlay?.setPadPresent(Native.padCount() > 0) }
        }

        override fun onInputDeviceChanged(deviceId: Int) {}
    }

    override fun getLibraries(): Array<String> = arrayOf("SDL2", "SDL", "mugen")

    override fun onCreate(savedInstanceState: Bundle?) {
        // D-017: SDL2 publishes the accelerometer as a joystick by default and the engine opens every joystick (Pads_Init),
        // so tilting the phone counted as pad input. SDL reads this hint from the environment; it must be set before SDL starts.
        try {
            Os.setenv("SDL_ACCELEROMETER_AS_JOYSTICK", "0", true)
        } catch (e: Exception) {
            Log.w("mugen", "setenv SDL_ACCELEROMETER_AS_JOYSTICK failed: $e")
        }
        if (BuildConfig.MUGEN_DIAG) {
            UiWatchdog.start()      // REMOVER-NO-RELEASE item 4 (docs/android-port/05-...). diagnostic: logs the UI thread stack if it stops answering (tag mugen-ui)
        }
        if (savedInstanceState != null) {
            // P11 (D-043): Android recreated this activity after killing the process; the launcher did not run, so redo its setup
            try {
                Native.initPlatform(GameFolder.current(this).absolutePath)
                Native.setStartMode(0)
            } catch (t: Throwable) {
                Log.w("mugen", "platform setup after process death failed: $t")
            }
        }
        InputPrefs.load(this)
        val gameFolder = GameFolder.current(this)
        KeyMap.refresh(gameFolder, true)
        MenuVideo.setGameFolder(gameFolder)
        super.onCreate(savedInstanceState)
        // P11 (D-043): the screen stays on while playing; the picture may extend into the notch/cutout area (landscape)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= 28) {
            window.attributes = window.attributes.also {
                it.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
            }
        }
        installTouchOverlay()
        inputManager = (getSystemService(INPUT_SERVICE) as? InputManager)?.also { it.registerInputDeviceListener(deviceListener, null) }
        enterImmersive()
    }

    /** P10 (D-040): immersive screen (no bars); swipes from the edges only show them for a moment. */
    private fun enterImmersive() {
        @Suppress("DEPRECATION")
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
    }

    /** Gamepads are translated here into keyboard keys (D-040) and never reach SDL, whose joystick path has no hot-plug. */
    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        val m = pauseMenu
        if (m != null && m.isOpen && (event.keyCode == KeyEvent.KEYCODE_BACK || KeyEvent.isGamepadButton(event.keyCode) ||
                event.keyCode == KeyEvent.KEYCODE_DPAD_UP || event.keyCode == KeyEvent.KEYCODE_DPAD_DOWN ||
                event.keyCode == KeyEvent.KEYCODE_DPAD_LEFT || event.keyCode == KeyEvent.KEYCODE_DPAD_RIGHT ||
                event.keyCode == KeyEvent.KEYCODE_DPAD_CENTER)) {
            return m.onPadKey(event)            // P17 (D-096): the pause menu has the pad and Back while it is open
        }
        if (GamepadInput.onKey(event)) return true
        return super.dispatchKeyEvent(event)
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean {
        if (pauseMenu?.isOpen == true && GamepadInput.isPad(event.source)) {
            pauseMenu?.onPadMotion(event)
            return true
        }
        if (GamepadInput.onMotion(event)) return true
        return super.dispatchGenericMotionEvent(event)
    }

    @Suppress("DEPRECATION")
    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        // P11 M11.2 (D-062): every level from "UI hidden" up, with the resident memory, so a device log shows what the system asked for
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) Log.w("mugen-life", "onTrimMemory level=$level rss=${rssMiB()}")
    }

    /** Resident memory of the process in MiB (from /proc/self/status), or -1. */
    private fun rssMiB(): Long = try {
        java.io.File("/proc/self/status").readLines().firstOrNull { it.startsWith("VmRSS:") }
            ?.filter { it.isDigit() }?.toLong()?.div(1024) ?: -1
    } catch (e: Exception) { -1 }

    override fun onStop() {
        Log.i("mugen-life", "onStop rss=${rssMiB()}")
        super.onStop()
    }

    override fun onDestroy() {
        inputManager?.unregisterInputDeviceListener(deviceListener)
        overlay?.releaseAll()
        GamepadInput.releaseAll()
        PauseControl.menu = null
        super.onDestroy()
    }

    /** P10-min (D-024): minimal touch controls over the SDL surface; they inject keys through SDLActivity.onNativeKeyDown/Up. */
    private fun installTouchOverlay() {
        val root = SDLActivity.getContentView() as? ViewGroup
        if (root == null) {      // libraries failed to load (SDLActivity shows its own error): nothing to draw on
            Log.w("mugen-touch", "no content view; touch controls not installed")
            return
        }
        val o = TouchOverlay(this)
        root.addView(o, RelativeLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        overlay = o
        val pm = PauseMenuView(this)             // P17 (D-096): above the touch controls, hidden until the pause button
        root.addView(pm, RelativeLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        pauseMenu = pm
        PauseControl.menu = pm
        o.setPadPresent(Native.padCount() > 0)      // a pad already connected when the game opens: no touch controls
    }

    override fun onPause() {
        MenuVideo.setForeground(false)
        Log.i("mugen-life", "onPause")
        overlay?.releaseAll()       // nothing stays pressed in the background
        GamepadInput.releaseAll()
        super.onPause()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        if (!hasFocus) {
            overlay?.releaseAll()
            GamepadInput.releaseAll()
        } else {
            enterImmersive()
        }
        super.onWindowFocusChanged(hasFocus)
    }

    override fun onResume() {
        super.onResume()
        MenuVideo.setForeground(true)
        Log.i("mugen-life", "onResume rss=${rssMiB()}")
        Native.activity = this      // the engine's error dialog (Native.showError) has to appear over this activity
        InputPrefs.load(this)       // the controls screen may have changed them
        try { Native.setDebugForce(InputPrefs.debugForce) } catch (t: Throwable) { Log.w("mugen-input", "setDebugForce failed: $t") }
        KeyMap.refresh(GameFolder.current(this))
        overlay?.reloadPrefs()
    }
}
