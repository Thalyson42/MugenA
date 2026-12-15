package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Bundle
import android.view.Gravity
import android.view.ViewTreeObserver
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.io.File

/**
 * P11 (D-044): the entry point. The game runs in the folder the user picked (GameFolder). First run: asks for it. Next runs:
 * if the folder is still complete the engine starts straight away; if something is missing this screen comes back and says
 * what. "Diagnóstico" keeps the old diagnostic screen (REMOVER-NO-RELEASE items stay valid).
 */
class LauncherActivity : Activity() {
    companion object {
        internal const val FOLDER_CHANGE_ENTRY = "io.github.thalyson42.mugen.FolderChangeLauncher"
        internal const val EXTRA_GAME_FOLDER = "gameFolderFromOptions"
        private const val REQ_TREE = 1
        private const val REQ_ALL_FILES = 3
        private const val PICKED_FOLDER = "pickedFolder"
        private const val AUTO_LAUNCH = "autoLaunch"
        private const val REOPEN_AFTER_PICK = "reopenAfterPick"
    }

    private lateinit var dir: File
    private lateinit var status: TextView
    private lateinit var play: Button
    private lateinit var perm: Button
    private lateinit var choose: Button
    private var pickedFolder: File? = null
    private var reopenAfterPick = false
    private var preparingFolder = false
    private var folderError: String? = null
    private var checkedScreenpack: File? = null
    private var holdLaunchScreen = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        pickedFolder = savedInstanceState?.getString(PICKED_FOLDER)?.let(::File)
        reopenAfterPick = savedInstanceState?.getBoolean(REOPEN_AFTER_PICK) ?: false
        if (savedInstanceState == null && intent.component?.className == FOLDER_CHANGE_ENTRY) {
            intent.getStringExtra(EXTRA_GAME_FOLDER)?.let { path ->
                pickedFolder = File(path)
                reopenAfterPick = true
            }
        }
        InputPrefs.load(this)

        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(48, 48, 48, 48)
            gravity = Gravity.CENTER_HORIZONTAL
        }
        col.addView(TextView(this).apply { text = "MUGEN"; textSize = 32f; gravity = Gravity.CENTER })
        status = TextView(this).apply { textSize = 16f; setPadding(0, 32, 0, 16) }
        col.addView(status)
        play = Button(this).apply { text = "Jogar"; setOnClickListener { startGame() } }
        col.addView(play)
        perm = Button(this).apply { text = "Permitir acesso aos arquivos"; setOnClickListener { askPermission() } }
        col.addView(perm)
        choose = Button(this).apply {
            text = "Escolher pasta do M.U.G.E.N"
            setOnClickListener {
                @Suppress("DEPRECATION")
                startActivityForResult(GameFolder.pickIntent(), REQ_TREE)
            }
        }
        col.addView(choose)
        if (BuildConfig.MUGEN_DIAG) {      // P12 (D-064): the diagnostic screen only exists in the diagnostic build
            col.addView(Button(this).apply {
                text = "Diagnóstico"
                setOnClickListener { startActivity(Intent(this@LauncherActivity, MainActivity::class.java)) }
            })
        }
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; addView(col) })

        // Keep Android's launch screen while a known game folder is checked.
        if (savedInstanceState == null || savedInstanceState.getBoolean(AUTO_LAUNCH)) {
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
        outState.putBoolean(REOPEN_AFTER_PICK, reopenAfterPick)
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
        perm.visibility = if (needPerm) android.view.View.VISIBLE else android.view.View.GONE
        choose.isEnabled = !preparingFolder
        if (preparingFolder) return false
        if (picked != null && !needPerm) {
            prepareFolder(picked, newlyPicked = true, openWhenReady = reopenAfterPick)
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
        play.isEnabled = ready
        play.text = if (updatePending) "Retomar atualização" else "Jogar"
        val message = when {
            needPerm -> "O app precisa de permissão para ler a pasta do jogo:\n${dir.absolutePath}\n\nToque em \"Permitir acesso aos arquivos\"."
            updatePending -> "Conclua a atualização do Espelho para iniciar o jogo."
            ready -> "Jogo pronto: ${report!!.message}\n\nPasta: ${dir.absolutePath}"
            else -> "Não consigo iniciar o jogo.\n${report!!.message}\n\nPasta: ${dir.absolutePath}\n\nToque em \"Escolher pasta do M.U.G.E.N\" e selecione a pasta que tem data, chars, stages, sound e font."
        }
        status.text = folderError?.let { "$it\n\n$message" } ?: message
        return ready && !updatePending
    }

    private fun prepareFolder(folder: File, newlyPicked: Boolean, openWhenReady: Boolean = false) {
        preparingFolder = true
        choose.isEnabled = false
        play.isEnabled = false
        status.text = if (newlyPicked) {
            "Preparando a pasta do jogo:\n${folder.absolutePath}"
        } else {
            "Verificando a versão do screenpack Espelho…"
        }
        val app = applicationContext
        Thread {
            var prepared: File? = null
            val error = try {
                val root = if (newlyPicked) GameFolder.findRoot(folder) else folder
                val report = GameData.validate(root)
                if (report.ok) {
                    val names = app.assets.list(BundledScreenpack.ASSET_DIR).orEmpty()
                    val changedFolder = newlyPicked && (!GameFolder.hasSelection(app) ||
                        root.canonicalFile != GameFolder.current(app).canonicalFile)
                    if (changedFolder) {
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
                val action = if (newlyPicked) "preparar a pasta do M.U.G.E.N." else "atualizar o Espelho."
                "Não consegui $action ${e.message.orEmpty()}"
            }
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    preparingFolder = false
                    pickedFolder = null
                    reopenAfterPick = false
                    checkedScreenpack = prepared ?: if (newlyPicked) checkedScreenpack else folder
                    if (newlyPicked || openWhenReady || error != null) folderError = error
                    if (refresh() && openWhenReady && error == null) startGame()
                    else showLauncher()
                }
            }
        }.start()
    }

    private fun startGame() {
        if (!refresh()) {
            showLauncher()
            if (!preparingFolder && play.isEnabled) prepareFolder(dir, newlyPicked = false, openWhenReady = true)
            return
        }
        try {
            Native.initPlatform(dir.absolutePath)      // chdir to the game folder: data/mugen.cfg, chars/..., mugen.log (D-044)
        } catch (t: Throwable) {
            status.text = "libmugen.so não carregou: $t"
            showLauncher()
            return
        }
        Native.setStartMode(0)      // MUGEN_START_ENGINE
        startActivity(Intent(this, MugenActivity::class.java))
        finish()        // P15 (D-080): this screen is only for the first start / a missing folder; leaving the game (Esc on the title) closes the app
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
            reopenAfterPick = false
            folderError = if (pickedFolder == null) {
                "Escolha uma pasta do armazenamento interno ou do cartão SD."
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
