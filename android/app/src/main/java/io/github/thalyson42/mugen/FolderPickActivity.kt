package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Process
import android.widget.Toast
import java.io.File

/**
 * P15 (D-078): "Choose Game Folder" of the engine's Options menu (the engine already asked "The app needs to restart. Continue?").
 * Opens the folder picker over the game. Once the folder is readable and valid,
 * restart into the launcher so it can install the bundled screenpack before
 * saving the selection and starting the engine.
 */
class FolderPickActivity : Activity() {
    private var pickedFolder: File? = null
    private var askedPermission = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        pickedFolder = savedInstanceState?.getString(PICKED_FOLDER)?.let(::File)
        askedPermission = savedInstanceState?.getBoolean(ASKED_PERMISSION) ?: false
        if (savedInstanceState == null) {
            @Suppress("DEPRECATION")
            startActivityForResult(GameFolder.pickIntent(), REQ_TREE)
        }
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        pickedFolder?.let { outState.putString(PICKED_FOLDER, it.absolutePath) }
        outState.putBoolean(ASKED_PERMISSION, askedPermission)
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
            pickedFolder = GameFolder.treeToPath(uri)
            if (pickedFolder == null) {
                refuse("Choose a folder on internal storage or an SD card.")
                return
            }
        }
        check()
    }

    private fun check() {
        val picked = pickedFolder ?: run {
            finish()
            return
        }
        if (GameFolder.needsPermission(this, picked) && !GameFolder.hasPermission(this)) {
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
        val dir = GameFolder.findRoot(picked)
        if (dir.absolutePath == GameFolder.current(this).absolutePath) {
            refuse("That is already the game folder.")
            return
        }
        val report = GameData.validate(dir)
        if (!report.ok) {
            refuse(report.message + "\nThe game folder was not changed.")
            return
        }
        restart(dir)
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        check()
    }

    private fun refuse(text: String) {
        Toast.makeText(this, text, Toast.LENGTH_LONG).show()
        finish()
    }

    private fun restart(dir: File) {
        val target = Intent()
            .setClassName(this, LauncherActivity.FOLDER_CHANGE_ENTRY)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK)
            .putExtra(LauncherActivity.EXTRA_GAME_FOLDER, dir.absolutePath)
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
        const val PICKED_FOLDER = "pickedFolder"
        const val ASKED_PERMISSION = "askedPermission"
    }
}
