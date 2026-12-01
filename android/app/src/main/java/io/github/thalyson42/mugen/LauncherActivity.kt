package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import java.io.File

/**
 * P11 (D-043): the real entry point of the app. Clean install -> "Escolher pasta do jogo" (system folder picker, the
 * files are copied into the app's own folder, D-005 (A)) -> "Jogar". The old diagnostic screen is still there under
 * "Diagnóstico" (REMOVER-NO-RELEASE items stay valid).
 */
class LauncherActivity : Activity() {
    private companion object {
        const val REQ_TREE = 1
    }

    private lateinit var dataDir: File
    private lateinit var status: TextView
    private lateinit var play: Button
    private lateinit var pick: Button
    private lateinit var cancel: Button
    private lateinit var bar: ProgressBar
    private lateinit var progress: TextView
    private val handler = Handler(Looper.getMainLooper())
    private val poll = object : Runnable {
        override fun run() {
            refresh()
            if (GameImporter.state.running) handler.postDelayed(this, 500)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        dataDir = getExternalFilesDir(null) ?: filesDir
        try {
            Native.initPlatform(dataDir.absolutePath)      // chdir to the data folder, mugen.log goes there (D-005)
        } catch (t: Throwable) {
            // libmugen.so failed to load: the status line says so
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
        play = Button(this).apply {
            text = "Jogar"
            setOnClickListener {
                Native.setStartMode(0)      // MUGEN_START_ENGINE
                startActivity(Intent(this@LauncherActivity, MugenActivity::class.java))
            }
        }
        col.addView(play)
        pick = Button(this).apply {
            text = "Escolher pasta do jogo (copiar)"
            setOnClickListener {
                val i = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                @Suppress("DEPRECATION")
                startActivityForResult(i, REQ_TREE)
            }
        }
        col.addView(pick)
        bar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 1000; visibility = View.GONE }
        col.addView(bar)
        progress = TextView(this).apply { textSize = 13f; visibility = View.GONE }
        col.addView(progress)
        cancel = Button(this).apply {
            text = "Cancelar cópia"; visibility = View.GONE
            setOnClickListener { GameImporter.cancel() }
        }
        col.addView(cancel)
        col.addView(Button(this).apply {
            text = "Controles"
            setOnClickListener { startActivity(Intent(this@LauncherActivity, ControlsActivity::class.java)) }
        })
        col.addView(Button(this).apply {
            text = "Diagnóstico"
            setOnClickListener { startActivity(Intent(this@LauncherActivity, MainActivity::class.java)) }
        })
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; addView(col) })
    }

    override fun onResume() {
        super.onResume()
        refresh()
        if (GameImporter.state.running) handler.post(poll)
    }

    override fun onPause() {
        handler.removeCallbacks(poll)
        super.onPause()
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQ_TREE || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        if (GameImporter.start(this, uri, dataDir)) handler.post(poll)
        refresh()
    }

    private fun refresh() {
        val s = GameImporter.state
        val report = GameData.validate(dataDir)
        if (s.running) window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) else window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        play.isEnabled = report.ok && !s.running
        pick.isEnabled = !s.running
        bar.visibility = if (s.running) View.VISIBLE else View.GONE
        progress.visibility = if (s.running || s.error != null) View.VISIBLE else View.GONE
        cancel.visibility = if (s.running) View.VISIBLE else View.GONE
        if (s.running) {
            bar.progress = if (s.bytesTotal > 0) (s.bytesDone * 1000 / s.bytesTotal).toInt() else 0
            val mb = { b: Long -> b / (1024 * 1024) }
            progress.text = s.phase + (if (s.filesTotal > 0) "\n${s.filesDone}/${s.filesTotal} arquivos, ${mb(s.bytesDone)}/${mb(s.bytesTotal)} MB" else "")
        } else {
            progress.text = s.error ?: ""
        }
        status.text = if (report.ok) "Jogo pronto: ${report.message}\n\nPasta: ${dataDir.absolutePath}"
        else "Jogo não encontrado.\n${report.message}\n\nToque em \"Escolher pasta do jogo\" e selecione a pasta do M.U.G.E.N (a que tem data, chars, stages, sound e font). Os arquivos são copiados para o app.\n\nPasta do app: ${dataDir.absolutePath}"
    }
}
