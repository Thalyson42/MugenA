package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Process

/**
 * P15 (D-078): lives in the ":restart" process. It ends the game's process (the engine keeps its state and the current
 * directory in it, so a new game folder needs a new process), then starts the app again and leaves.
 */
class RestartActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val pid = intent.getIntExtra(EXTRA_PID, -1)
        @Suppress("DEPRECATION")
        val target = intent.getParcelableExtra<Intent>(EXTRA_TARGET)
        if (pid > 0 && pid != Process.myPid()) Process.killProcess(pid)
        if (target != null) startActivity(target)
        finish()
        Process.killProcess(Process.myPid())
    }

    companion object {
        const val EXTRA_PID = "pid"
        const val EXTRA_TARGET = "target"
    }
}
