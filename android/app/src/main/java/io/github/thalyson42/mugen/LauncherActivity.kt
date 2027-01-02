package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.view.ViewTreeObserver
import java.io.File

/**
 * P11 (D-044): the entry point. The game runs in the folder the user picked (GameFolder). First run: asks for it. Next runs:
 * if the folder is still complete the engine starts straight away; if something is missing this screen comes back and says
 * what. "Diagnostics" keeps the old diagnostic screen (REMOVER-NO-RELEASE items stay valid).
 */
class LauncherActivity : Activity() {
    private companion object {
        const val REQ_TREE = 1
        const val REQ_ALL_FILES = 3
        const val PICKED_FOLDER = "pickedFolder"
        const val AUTO_LAUNCH = "autoLaunch"
        const val FOLDER_ERROR = "folderError"
    }

    private lateinit var dir: File
    private val launcher by lazy {
        LauncherView(this).also { view ->
            view.secondary.setOnClickListener { chooseFolder() }
            view.diagnostics.setOnClickListener { startActivity(Intent(this, MainActivity::class.java)) }
            setContentView(view)
        }
    }
    private var pickedFolder: File? = null
    private var preparingFolder = false
    private var folderError: String? = null
    private var checkedScreenpack: File? = null
    private var holdLaunchScreen = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        pickedFolder = savedInstanceState?.getString(PICKED_FOLDER)?.let(::File)
        folderError = savedInstanceState?.getString(FOLDER_ERROR)
        InputPrefs.load(this)

        // Keep Android's launch screen while a known game folder is checked.
        if (pickedFolder == null && (savedInstanceState == null || savedInstanceState.getBoolean(AUTO_LAUNCH))) {
            if (refresh(openWhenReady = true)) startGame()
            else if (preparingFolder) deferFirstDraw()
        }
    }

    override fun onResume() {
        super.onResume()
        refresh()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        pickedFolder?.let { outState.putString(PICKED_FOLDER, it.absolutePath) }
        outState.putBoolean(AUTO_LAUNCH, holdLaunchScreen)
        outState.putString(FOLDER_ERROR, folderError)
    }

    private fun deferFirstDraw() {
        holdLaunchScreen = true
        val decor = window.decorView
        decor.viewTreeObserver.addOnPreDrawListener(object : ViewTreeObserver.OnPreDrawListener {
            override fun onPreDraw(): Boolean {
                if (holdLaunchScreen) return false
                decor.viewTreeObserver.removeOnPreDrawListener(this)
                return true
            }
        })
    }

    private fun showLauncher() {
        holdLaunchScreen = false
        window.decorView.invalidate()
    }

    /** Updates the screen; true when the game can start. */
    private fun refresh(openWhenReady: Boolean = false): Boolean {
        val picked = pickedFolder
        dir = picked ?: GameFolder.current(this)
        val needPerm = GameFolder.needsPermission(this, dir) && !GameFolder.hasPermission(this)
        if (preparingFolder) return false
        if (picked != null && !needPerm) {
            prepareFolder(picked, newlyPicked = true)
            return false
        }
        val report = if (needPerm) null else GameData.validate(dir)
        val ready = report != null && report.ok
        if (ready && checkedScreenpack != dir) {
            prepareFolder(dir, newlyPicked = false, openWhenReady)
            return false
        }
        if (ready) TouchPresets(dir).prepare()
        val updatePending = ready && BundledScreenpack.activeUpdatePending(dir)
        if (openWhenReady && ready && !updatePending && folderError == null) return true
        val error = folderError
        when {
            needPerm -> {
                val permission = if (android.os.Build.VERSION.SDK_INT >= 30) "all files access" else "storage access"
                launcher.show("FILE ACCESS", "Allow $permission so MugenA can read and save game files.",
                    dir.absolutePath, "Allow Access", changeFolder = true)
                launcher.primary.setOnClickListener { askPermission() }
            }
            updatePending -> {
                launcher.show("UPDATE PAUSED", error ?: "Finish updating Espelho to play.", dir.name,
                    "Resume Update", changeFolder = true)
                launcher.primary.setOnClickListener { prepareFolder(dir, newlyPicked = false, openWhenReady = true) }
            }
            ready -> {
                launcher.show(if (error == null) "READY TO PLAY" else "FOLDER ERROR",
                    error ?: report!!.message, dir.absolutePath, "Play", changeFolder = true)
                launcher.primary.setOnClickListener { startGame() }
            }
            error != null || GameFolder.hasSelection(this) -> {
                launcher.show("CHECK FOLDER", error ?: report!!.message,
                    if (error == null) dir.absolutePath else "", "Choose Folder")
                launcher.primary.setOnClickListener { chooseFolder() }
            }
            else -> {
                launcher.show("GAME FOLDER", "Select the M.U.G.E.N folder\nwith these subfolders.",
                    "data  •  chars  •  stages  •  sound  •  font", "Choose Folder")
                launcher.primary.setOnClickListener { chooseFolder() }
            }
        }
        return ready && !updatePending
    }

    private fun prepareFolder(folder: File, newlyPicked: Boolean, openWhenReady: Boolean = false) {
        preparingFolder = true
        if (!openWhenReady || window.decorView.isLaidOut) {
            val message = if (newlyPicked) "Preparing your game folder…" else "Checking the Espelho screenpack…"
            launcher.show("SETTING UP", message, folder.name, null)
        }
        val app = applicationContext
        Thread {
            var prepared: File? = null
            val error = try {
                val root = if (newlyPicked) GameFolder.findRoot(folder) else folder
                val report = GameData.validate(root)
                if (report.ok) {
                    val names = app.assets.list(BundledScreenpack.ASSET_DIR).orEmpty()
                    if (newlyPicked && !GameFolder.hasSelection(app)) {
                        BundledScreenpack.install(root, names) { app.assets.open(it) }
                    } else {
                        BundledScreenpack.updateInstalled(root, names) { app.assets.open(it) }
                    }
                    if (newlyPicked) GameFolder.save(app, root)
                    prepared = root
                    null
                } else {
                    report.message
                }
            } catch (e: Exception) {
                val action = if (newlyPicked) "prepare the game folder" else "update Espelho"
                "Could not $action. ${e.message.orEmpty()}"
            }
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    preparingFolder = false
                    pickedFolder = null
                    checkedScreenpack = prepared ?: if (newlyPicked) checkedScreenpack else folder
                    folderError = error
                    if (refresh(openWhenReady) && openWhenReady && error == null) startGame()
                    else showLauncher()
                }
            }
        }.start()
    }

    private fun startGame() {
        if (!refresh(openWhenReady = true)) {
            showLauncher()
            return
        }
        try {
            Native.initPlatform(dir.absolutePath)      // chdir to the game folder: data/mugen.cfg, chars/..., mugen.log (D-044)
        } catch (t: Throwable) {
            launcher.show("STARTUP ERROR", "Could not load the game engine.", t.toString(),
                "Try Again", changeFolder = true)
            launcher.primary.setOnClickListener { startGame() }
            showLauncher()
            return
        }
        Native.setStartMode(0)      // MUGEN_START_ENGINE
        startActivity(Intent(this, MugenActivity::class.java))
        finish()        // P15 (D-080): this screen is only for the first start / a missing folder; leaving the game (Esc on the title) closes the app
    }

    @Suppress("DEPRECATION")
    private fun chooseFolder() {
        startActivityForResult(GameFolder.pickIntent(), REQ_TREE)
    }

    private fun askPermission() {
        val i = GameFolder.permissionIntent(this)
        if (i != null) {
            @Suppress("DEPRECATION")
            startActivityForResult(i, REQ_ALL_FILES)
        } else {
            requestPermissions(arrayOf(android.Manifest.permission.WRITE_EXTERNAL_STORAGE), GameFolder.REQ_PERMISSION)
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_TREE && resultCode == RESULT_OK && data?.data != null) {
            pickedFolder = data.data?.let(GameFolder::treeToPath)
            folderError = if (pickedFolder == null) {
                "Choose a folder on internal storage or an SD card."
            } else null
            refresh()
            if (pickedFolder != null && GameFolder.needsPermission(this, dir) && !GameFolder.hasPermission(this)) askPermission()
        } else {
            refresh()
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        refresh()
    }
}
