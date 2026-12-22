package io.github.thalyson42.mugen

import android.util.Log
import org.libsdl.app.SDLActivity

/**
 * P10 (D-040): the single door to the engine's keyboard. Several sources (the touch overlay, debug shortcuts) may hold the
 * same key; SDL gets one key-down when the first of them presses it and one key-up when the last of them lets go.
 * Main thread only.
 */
object KeyInjector {
    private const val TAG = "mugen-input"
    private val counts = HashMap<Int, Int>()

    fun press(code: Int) {
        if (code < 0) return
        val n = (counts[code] ?: 0) + 1
        counts[code] = n
        if (n == 1) send(code, true)
    }

    fun release(code: Int) {
        if (code < 0) return
        val n = counts[code] ?: return
        if (n <= 1) {
            counts.remove(code)
            send(code, false)
        } else {
            counts[code] = n - 1
        }
    }

    private fun send(code: Int, down: Boolean) {
        try {
            if (down) SDLActivity.onNativeKeyDown(code) else SDLActivity.onNativeKeyUp(code)
        } catch (t: Throwable) {
            Log.w(TAG, "native key $code failed: $t")
        }
    }
}
