package io.github.thalyson42.mugen

import android.app.Activity
import android.app.ActivityManager
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.opengl.GLES20
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import java.io.File
import kotlin.concurrent.thread
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

// REMOVER-NO-RELEASE item 7 (docs/android-port/05-diagnosticos-a-remover.md): decide in P11 what stays as a user-facing "About/Diagnostics" screen.
/**
 * Diagnostic app. P1: reports the device facts that decision D-010 asks for (Android version, ABI, GLES, Vulkan
 * features, screen, RAM) and the versions of the libraries linked into libmugen.so. P3a: also sets the data directory
 * of the engine (D-005) and runs the self-test of the platform layer. P3b: a button starts MugenActivity (SDLActivity),
 * whose SDL_main writes sdl-probe.txt in the data directory; it is appended to the report on return. The report is shown, logged (tag "mugen-diag")
 * and can be copied to paste into docs/android-port/03-decisoes.md or LOG.md.
 */
class MainActivity : Activity() {
    private lateinit var report: TextView
    private var deviceInfo = ""
    private var glInfo = "GLES: (waiting for the GL context)"
    private var nativeInfo = ""
    private var platformInfo = "P3a self-test: running..."
    private var dataDir = ""
    private var engineInfo = "P3b engine: not started yet (tap \"Start engine\")"
    private var sdlInfo = "P3b SDL 1.2 probe: not run yet (tap \"Run SDL 1.2 probe\")"

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        nativeInfo = try {
            Native.libraryVersions()
        } catch (e: UnsatisfiedLinkError) {
            "libmugen.so failed to load: ${e.message}"
        }
        deviceInfo = collectDeviceInfo()

        // D-005: the game's files live in the app's own folder. getExternalFilesDir is /sdcard/Android/data/<package>/files
        // (needs no permission); the internal folder is only a fallback when there is no external storage.
        dataDir = GameFolder.current(this).absolutePath
        val platformReady = try {
            Native.initPlatform(dataDir)
        } catch (e: Throwable) {          // libmugen.so did not load (UnsatisfiedLinkError, ExceptionInInitializerError)
            false
        }
        if (platformReady) {
            thread(name = "p3a-selftest") {
                val result = try { Native.platformSelfTest(cacheDir.absolutePath) } catch (e: Throwable) { "P3a self-test crashed: $e" }
                runOnUiThread {
                    platformInfo = result
                    refresh()
                }
            }
        } else {
            platformInfo = "P3a: initPlatform failed for $dataDir"
        }

        // targetSdk 35 draws edge to edge: without this the buttons sit under the status bar (the P1 "Copy report" bug,
        // not yet confirmed on the device).
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            fitsSystemWindows = true
        }
        val errorButton = Button(this).apply {
            text = "Test error dialog"
            setOnClickListener { thread(name = "p3a-error") { Native.testError() } }
        }
        val sdlButton = Button(this).apply {
            text = "Run SDL 1.2 probe (P3b M1b, 15 s)"
            setOnClickListener {
                // no stale report: if the probe dies before writing, the report says so instead of showing an old run
                if (dataDir.isNotEmpty()) File(dataDir, "sdl-probe.txt").delete()
                sdlInfo = "P3b SDL probe: no report written (the probe crashed or did not start; see logcat -s mugen-sdl)"
                Native.setStartMode(1)      // MUGEN_START_SDL_PROBE
                startActivity(Intent(this@MainActivity, MugenActivity::class.java))
            }
        }
        val controlsButton = Button(this).apply {
            text = "Controles (P10)"
            setOnClickListener { startActivity(Intent(this@MainActivity, ControlsActivity::class.java)) }
        }
        val engineButton = Button(this).apply {
            text = "Start engine (P3b M2)"
            setOnClickListener {
                Native.setStartMode(0)      // MUGEN_START_ENGINE
                engineInfo = "P3b engine: started; mugen.log is read when this screen comes back"
                startActivity(Intent(this@MainActivity, MugenActivity::class.java))
            }
        }
        val copy = Button(this).apply {
            text = "Copy report"
            setOnClickListener {
                val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                cm.setPrimaryClip(ClipData.newPlainText("mugen-diag", fullReport()))
                Toast.makeText(this@MainActivity, "Copied", Toast.LENGTH_SHORT).show()
            }
        }
        // P12 M12.4 (D-067): the report a tester sends back: device, app/variant, the video settings, what the engine said about the
        // renderer, the performance lines and the tail of mugen.log, in one text (shared as text, and saved in the game folder).
        val shareReport = Button(this).apply {
            text = "Compartilhar relatório de teste"
            setOnClickListener {
                val send = Intent(Intent.ACTION_SEND).apply {
                    type = "text/plain"
                    putExtra(Intent.EXTRA_SUBJECT, "MugenA: relatório de teste (${Build.MODEL})")
                    putExtra(Intent.EXTRA_TEXT, testReport())
                }
                try { startActivity(Intent.createChooser(send, "Enviar relatório")) } catch (e: Exception) { Toast.makeText(this@MainActivity, "Nenhum app para compartilhar: $e", Toast.LENGTH_LONG).show() }
            }
        }
        val saveReport = Button(this).apply {
            text = "Salvar relatório na pasta do jogo"
            setOnClickListener {
                val f = File(dataDir, "mugen-report.txt")
                val msg = try { f.writeText(testReport(), Charsets.UTF_8); "Salvo em ${f.absolutePath}" } catch (e: Exception) { "Não consegui salvar: $e" }
                Toast.makeText(this@MainActivity, msg, Toast.LENGTH_LONG).show()
            }
        }
        report = TextView(this).apply {
            setTextIsSelectable(true)
            setPadding(24, 24, 24, 24)
            typeface = android.graphics.Typeface.MONOSPACE
        }
        val scroll = ScrollView(this).apply { addView(report) }

        // A tiny GLSurfaceView only to obtain a GLES context and read glGetString.
        val gl = GLSurfaceView(this).apply {
            setEGLContextClientVersion(3)
            setRenderer(object : GLSurfaceView.Renderer {
                override fun onSurfaceCreated(unused: GL10?, config: EGLConfig?) {
                    val size = IntArray(1)
                    GLES20.glGetIntegerv(GLES20.GL_MAX_TEXTURE_SIZE, size, 0)
                    val info = "GL_VERSION: ${GLES20.glGetString(GLES20.GL_VERSION)}\n" +
                        "GL_RENDERER: ${GLES20.glGetString(GLES20.GL_RENDERER)}\n" +
                        "GL_VENDOR: ${GLES20.glGetString(GLES20.GL_VENDOR)}\n" +
                        "GL_MAX_TEXTURE_SIZE: ${size[0]}\n" +
                        "GL_EXTENSIONS: ${GLES20.glGetString(GLES20.GL_EXTENSIONS)}"
                    runOnUiThread {
                        glInfo = info
                        refresh()
                    }
                }
                override fun onSurfaceChanged(unused: GL10?, w: Int, h: Int) {}
                override fun onDrawFrame(unused: GL10?) {}
            })
            renderMode = GLSurfaceView.RENDERMODE_WHEN_DIRTY
        }

        root.addView(shareReport)
        root.addView(saveReport)
        root.addView(copy)
        root.addView(errorButton)
        root.addView(sdlButton)
        root.addView(engineButton)
        root.addView(controlsButton)
        root.addView(gl, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 4))
        root.addView(scroll, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)
        refresh()
    }

    private fun refresh() {
        val text = fullReport()
        report.text = text
        Log.i("mugen-diag", text)
    }

    private fun fullReport() =
        "$deviceInfo\n\n$glInfo\n\n--- libmugen.so ---\n$nativeInfo\n\n--- data directory (D-005) ---\n$dataDir\n" +
            "Copy the M.U.G.E.N 1.1b1 files here (data, chars, stages, sound, font...).\n\n$platformInfo\n\n--- P3b SDL probe ---\n$sdlInfo\n\n--- P3b engine: tail of mugen.log (self-test or engine) ---\n$engineInfo"

    /** P12 M12.4 (D-067): the text a tester sends back. Plays no part in the game. */
    private fun testReport(): String {
        val sb = StringBuilder()
        val ver = try { packageManager.getPackageInfo(packageName, 0).let { "${it.versionName} (${if (android.os.Build.VERSION.SDK_INT >= 28) it.longVersionCode else 0})" } } catch (e: Exception) { "?" }
        sb.appendLine("=== MugenA: relatório de teste ===")
        sb.appendLine("App: $packageName $ver, ${if (BuildConfig.MUGEN_DIAG) "diagnóstico" else "release"}")
        sb.appendLine(deviceInfo)
        // the GL driver, without the long extension list
        sb.appendLine(glInfo.lines().filter { !it.startsWith("GL_EXTENSIONS") }.joinToString("\n"))
        sb.appendLine("Pasta do jogo: $dataDir")
        val cfgText = VideoCfg.read(VideoCfg.file(File(dataDir)))
        if (cfgText == null) {
            sb.appendLine("mugen.cfg: não consegui ler")
        } else {
            sb.appendLine("mugen.cfg: RenderMode=${VideoCfg.get(cfgText, "Video", "RenderMode")} GameWidth=${VideoCfg.get(cfgText, "Config", "GameWidth")} " +
                "GameHeight=${VideoCfg.get(cfgText, "Config", "GameHeight")} VulkanValidation=${VideoCfg.get(cfgText, "Video", "VulkanValidation")}")
        }
        val log = File(dataDir, "mugen.log")
        if (!log.exists()) {
            sb.appendLine("\nmugen.log: não existe (o jogo ainda não foi iniciado nesta pasta)")
        } else {
            val lines = try { log.readLines(Charsets.ISO_8859_1) } catch (e: Exception) { listOf("mugen.log ilegível: $e") }
            val key = Regex("(vulkan:|gles:|android:|perf2:|failed|fall|crash|ANR|mugen-wd)", RegexOption.IGNORE_CASE)
            sb.appendLine("\n--- linhas importantes do mugen.log (as últimas 30) ---")
            lines.filter { key.containsMatchIn(it) }.takeLast(30).forEach { sb.appendLine(it.take(400)) }
            sb.appendLine("\n--- fim do mugen.log (últimas 40 linhas) ---")
            lines.takeLast(40).forEach { sb.appendLine(it.take(400)) }
        }
        sb.appendLine("\n--- o que você fez (preencha) ---")
        sb.appendLine("Renderizador usado: ____   Personagens/cenário: ____   Fps percebido: ____   Travou/fechou: ____   Som: ____   Toque/controle: ____")
        return sb.toString()
    }

    override fun onResume() {
        super.onResume()
        Native.activity = this
        // The probe's SDL_main leaves its report in the data directory; show the latest one (if the activity ran).
        if (dataDir.isNotEmpty()) {
            val log = File(dataDir, "mugen.log")
            if (log.exists()) {      // also after a crash that restarted the app: the log is what is left
                engineInfo = try {
                    val t = log.readText(Charsets.ISO_8859_1)
                    if (t.length > 8000) "...\n" + t.takeLast(8000) else t
                } catch (e: Exception) { "mugen.log unreadable: $e" }
                refresh()
            }
            val f = File(dataDir, "sdl-probe.txt")
            if (f.exists()) {
                sdlInfo = try { f.readText() } catch (e: Exception) { "sdl-probe.txt unreadable: $e" }
                refresh()
            }
        }
    }

    override fun onPause() {
        if (Native.activity === this) Native.activity = null
        super.onPause()
    }

    private fun getprop(name: String): String = try {
        val p = ProcessBuilder("getprop", name).redirectErrorStream(true).start()
        p.inputStream.bufferedReader().readText().trim()
    } catch (e: Exception) {
        "?"
    }

    @Suppress("DEPRECATION")
    private fun collectDeviceInfo(): String {
        val sb = StringBuilder()
        sb.appendLine("Device: ${Build.MANUFACTURER} ${Build.MODEL} (${Build.DEVICE})")
        if (Build.VERSION.SDK_INT >= 31) sb.appendLine("SoC: ${Build.SOC_MANUFACTURER} ${Build.SOC_MODEL}")
        sb.appendLine("Android: ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})")
        sb.appendLine("ro.product.cpu.abi: ${getprop("ro.product.cpu.abi")}")
        sb.appendLine("SUPPORTED_ABIS: ${Build.SUPPORTED_ABIS.joinToString()}")

        val am = getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
        val mem = ActivityManager.MemoryInfo().also { am.getMemoryInfo(it) }
        sb.appendLine("RAM: total ${mem.totalMem shr 20} MB, available ${mem.availMem shr 20} MB")
        sb.appendLine("reqGlEsVersion (system): 0x${Integer.toHexString(am.deviceConfigurationInfo.reqGlEsVersion)}")

        val vk = packageManager.systemAvailableFeatures
            .filter { it.name?.startsWith("android.hardware.vulkan") == true }
            .joinToString { "${it.name}=0x${Integer.toHexString(it.version)}" }
        sb.appendLine("Vulkan features: ${vk.ifEmpty { "none reported" }}")

        val dm = resources.displayMetrics
        val refresh = windowManager.defaultDisplay.refreshRate
        sb.append("Display: ${dm.widthPixels}x${dm.heightPixels} px, ${dm.densityDpi} dpi, $refresh Hz")
        return sb.toString()
    }
}
