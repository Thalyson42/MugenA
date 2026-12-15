package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Process
import android.widget.Toast
import java.io.File

/**
 * P15 (D-078): "Choose Game Folder" of the engine's Options menu (the engine already asked "The app needs to restart. Continue?").
 * It has no screen: it opens the system folder picker over the game, checks the folder (permission, a game inside) and, when it is
 * good, saves it and restarts the app, which then starts the game in the new folder. Cancelled or refused: nothing changes and the
 * game goes on where it was.
 */
class FolderPickActivity : Activity() {
    private var old: File? = null
    private var askedPermission = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        old = GameFolder.current(this)
        if (savedInstanceState == null) {
            @Suppress("DEPRECATION")
            startActivityForResult(GameFolder.pickIntent(), REQ_TREE)
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_TREE) {
            val uri = data?.data
            if (resultCode != RESULT_OK || uri == null) {
                finish()
                return
            }
            val err = GameFolder.onPicked(this, uri)
            if (err != null) {
                refuse(err)
                return
            }
        }
        check()
    }

    /** The folder is saved; it still has to be readable and hold a game. */
    private fun check() {
        val dir = GameFolder.current(this)
        if (dir.absolutePath == old?.absolutePath) {
            Toast.makeText(this, "That is already the game folder.", Toast.LENGTH_LONG).show()
            finish()
            return
        }
        if (GameFolder.needsPermission(this, dir) && !GameFolder.hasPermission(this)) {
            if (askedPermission) {
                refuse("Storage access was not granted. The game folder was not changed.")
                return
            }
            askedPermission = true
            val i = GameFolder.permissionIntent(this)
            if (i != null) {
                @Suppress("DEPRECATION")
                startActivityForResult(i, REQ_PERM)
            } else {
                requestPermissions(arrayOf(android.Manifest.permission.WRITE_EXTERNAL_STORAGE), GameFolder.REQ_PERMISSION)
            }
            return
        }
        val report = GameData.validate(dir)
        if (!report.ok) {
            refuse(report.message + "\nThe game folder was not changed.")
            return
        }
        TouchPresets(dir).prepare()
        restart()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        check()
    }

    private fun refuse(text: String) {
        old?.let { GameFolder.save(this, it) }
        Toast.makeText(this, text, Toast.LENGTH_LONG).show()
        finish()
    }

    private fun restart() {
        val target = Intent(this, LauncherActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
        startActivity(
            Intent(this, RestartActivity::class.java)
                .putExtra(RestartActivity.EXTRA_TARGET, target)
                .putExtra(RestartActivity.EXTRA_PID, Process.myPid())
        )
        finish()
    }

    private companion object {
        const val REQ_TREE = 11
        const val REQ_PERM = 12
    }
}
