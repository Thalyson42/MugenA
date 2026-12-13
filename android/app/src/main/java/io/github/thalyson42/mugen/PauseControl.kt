package io.github.thalyson42.mugen

import android.util.Log
import android.widget.Toast

/**
 * P17 (D-096): the pause button of the touch controls and of the gamepad. In the engine, Pause freezes a fight and Pause
 * again continues it (Game_ReadInput), and only a fight can be paused. [toggle] either shows the pause menu
 * ([PauseMenuView], which has the debug shortcuts) and pauses the fight, or, with the menu off in the settings, just
 * sends the Pause key. The state is read back from the engine (`Native.fightFlags`), never guessed: a pause that came from
 * the keyboard or from the app losing focus is seen as well. Main thread only.
 */
object PauseControl {
    private const val TAG = "mugen-input"
    const val F_FIGHT = 1
    const val F_PAUSED = 2
    const val F_DEBUG = 4
    const val F_CONSOLE = 8

    /** Set by [MugenActivity] when it installs the menu. */
    @JvmField
    var menu: PauseMenuView? = null

    fun flags(): Int = try { Native.fightFlags() } catch (t: Throwable) { 0 }

    private const val F_TRAINING_MENU = 16
    fun inFight(): Boolean = (flags() and (F_FIGHT or F_TRAINING_MENU)) == F_FIGHT
    fun paused(): Boolean = (flags() and F_PAUSED) != 0

    /** The pause button (touch or gamepad). */
    fun toggle() {
        val m = menu
        if (m != null && m.isOpen) {
            m.close()
            return
        }
        val f = flags()
        if ((f and F_FIGHT) == 0) {
            Log.i(TAG, "pause: no fight running")
            m?.context?.let { Toast.makeText(it, "Pause is only available during a fight", Toast.LENGTH_SHORT).show() }
            return
        }
        if (InputPrefs.pauseMenu && m != null) {
            m.open()                                    // pauses the fight itself
        } else {
            DebugShortcuts.tapPause()                   // pause <-> continue, directly
        }
    }
}
