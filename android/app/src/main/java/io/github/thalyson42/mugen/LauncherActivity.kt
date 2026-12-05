package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Bundle
import android.view.Gravity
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
    private companion object {
        const val REQ_TREE = 1
        const val REQ_ALL_FILES = 3
    }

    private lateinit var dir: File
    private lateinit var status: TextView
    private lateinit var play: Button
    private lateinit var perm: Button

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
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
        col.addView(Button(this).apply {
            text = "Escolher pasta do M.U.G.E.N"
            setOnClickListener {
                @Suppress("DEPRECATION")
                startActivityForResult(GameFolder.pickIntent(), REQ_TREE)
            }
        })
        col.addView(Button(this).apply {
            text = "Controles"
            setOnClickListener { startActivity(Intent(this@LauncherActivity, ControlsActivity::class.java)) }
        })
        col.addView(Button(this).apply {
            text = "Vídeo"
            setOnClickListener { startActivity(Intent(this@LauncherActivity, VideoActivity::class.java)) }
        })
        col.addView(Button(this).apply {
            text = "Sobre"
            setOnClickListener { startActivity(Intent(this@LauncherActivity, AboutActivity::class.java)) }
        })
        if (BuildConfig.MUGEN_DIAG) {      // P12 (D-064): the diagnostic screen only exists in the diagnostic build
            col.addView(Button(this).apply {
                text = "Diagnóstico"
                setOnClickListener { startActivity(Intent(this@LauncherActivity, MainActivity::class.java)) }
            })
        }
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; addView(col) })

        // a cold start with a complete folder goes straight into the game
        if (savedInstanceState == null && refresh()) startGame()
    }

    override fun onResume() {
        super.onResume()
        refresh()
    }

    /** Updates the screen; true when the game can start. */
    private fun refresh(): Boolean {
        dir = GameFolder.current(this)
        val needPerm = GameFolder.needsPermission(this, dir) && !GameFolder.hasPermission(this)
        val report = if (needPerm) null else GameData.validate(dir)
        val ready = report != null && report.ok
        play.isEnabled = ready
        perm.visibility = if (needPerm) android.view.View.VISIBLE else android.view.View.GONE
        status.text = when {
            needPerm -> "O app precisa de permissão para ler a pasta do jogo:\n${dir.absolutePath}\n\nToque em \"Permitir acesso aos arquivos\"."
            ready -> "Jogo pronto: ${report!!.message}\n\nPasta: ${dir.absolutePath}"
            else -> "Não consigo iniciar o jogo.\n${report!!.message}\n\nPasta: ${dir.absolutePath}\n\nToque em \"Escolher pasta do M.U.G.E.N\" e selecione a pasta que tem data, chars, stages, sound e font."
        }
        return ready
    }

    private fun startGame() {
        if (!refresh()) return
        try {
            Native.initPlatform(dir.absolutePath)      // chdir to the game folder: data/mugen.cfg, chars/..., mugen.log (D-044)
        } catch (t: Throwable) {
            status.text = "libmugen.so não carregou: $t"
            return
        }
        Native.setStartMode(0)      // MUGEN_START_ENGINE
        startActivity(Intent(this, MugenActivity::class.java))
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
        if (requestCode == REQ_TREE && resultCode == RESULT_OK) {
            val uri = data?.data
            val err = if (uri != null) GameFolder.onPicked(this, uri) else null
            refresh()
            if (err != null) status.text = err + "\n\n" + status.text
            else if (GameFolder.needsPermission(this, dir) && !GameFolder.hasPermission(this)) askPermission()
        } else {
            refresh()
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        refresh()
    }
}
