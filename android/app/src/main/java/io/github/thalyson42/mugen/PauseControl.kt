package io.github.thalyson42.mugen

import android.util.Log

/**
 * P18: the pause button of the touch controls and of the gamepad only sends the Pause key. The pause menu itself
 * (Resume / Character Select / Main Menu, and the Debug window of the training) is drawn by the engine (`src/pausemenu.c`),
 * so nothing from the app covers the game screen. The state is read back from the engine (`Native.fightFlags`).
 * Main thread only.
 */
object PauseControl {
    private const val TAG = "mugen-input"
    const val F_FIGHT = 1
    const val F_PAUSED = 2
    const val F_DEBUG = 4
    const val F_CONSOLE = 8
    private const val F_FIGHT_MENU = 16

    fun flags(): Int = try { Native.fightFlags() } catch (t: Throwable) { 0 }
    fun fightScreen(): Boolean = (flags() and F_FIGHT) != 0
    fun inFight(): Boolean = (flags() and (F_FIGHT or F_FIGHT_MENU)) == F_FIGHT
    fun paused(): Boolean = (flags() and F_PAUSED) != 0

    /** The engine handles the menu and decides whether the fight clock keeps running. */
    fun toggle() {
        if (!fightScreen()) {
            Log.i(TAG, "pause: no fight running")
            return
        }
        DebugShortcuts.tapPause()
    }
}
