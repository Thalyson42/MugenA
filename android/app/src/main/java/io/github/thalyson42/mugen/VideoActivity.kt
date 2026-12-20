package io.github.thalyson42.mugen

import android.app.Activity
import android.os.Bundle
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.LinearLayout
import android.widget.TextView
import java.io.File

/**
 * P11 M11.1 (D-061): the video settings of the game folder's `data/mugen.cfg`: the renderer ([Video] RenderMode: System,
 * GLES or Vulkan) and the resolution of the game ([Config] GameWidth / GameHeight, and [Video] Width / Height when the
 * file has them). The choice is written at once and takes effect the next time the game starts. Nothing else in the
 * file is touched (see [VideoCfg]).
 */
class VideoActivity : Activity() {
    private class Preset(val label: String, val width: Int, val height: Int)

    private val renderers = arrayOf("System" to "Software (padrão, mais compatível)", "GLES" to "GLES (GPU)", "Vulkan" to "Vulkan (GPU; volta ao GLES se não servir)")
    private val presets = arrayOf(
        Preset("960 x 540 (mais leve)", 960, 540),
        Preset("1280 x 720 (padrão)", 1280, 720),
        Preset("1600 x 900 (900p)", 1600, 900),
        Preset("1920 x 1080 (1080p)", 1920, 1080),
    )

    private lateinit var cfg: File
    private lateinit var note: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        cfg = VideoCfg.file(GameFolder.current(this))
        val col = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(32, 32, 32, 32) }
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; addView(col) })

        val text = VideoCfg.read(cfg)
        if (text == null) {
            col.addView(TextView(this).apply { textSize = 16f; this.text = "Não achei ou não consegui ler:\n${cfg.absolutePath}\n\nEscolha a pasta do jogo no início e conceda o acesso aos arquivos." })
            return
        }

        col.addView(TextView(this).apply { textSize = 14f; this.text = "Arquivo: ${cfg.absolutePath}\nAs mudanças valem na próxima vez que o jogo iniciar." })

        col.addView(TextView(this).apply { textSize = 18f; this.text = "Renderizador"; setPadding(0, 32, 0, 8) })
        val curMode = VideoCfg.get(text, "Video", "RenderMode")
        val modeGroup = RadioGroup(this)
        var modeKnown = false
        renderers.forEachIndexed { i, (value, label) ->
            val rb = RadioButton(this).apply { id = 100 + i; this.text = label }
            if (curMode != null && curMode.equals(value, ignoreCase = true)) { rb.isChecked = true; modeKnown = true }
            modeGroup.addView(rb)
        }
        col.addView(modeGroup)
        if (!modeKnown) col.addView(TextView(this).apply { this.text = "Valor atual: ${curMode ?: "(sem RenderMode: Software)"}. Escolha uma opção para trocar." })
        modeGroup.setOnCheckedChangeListener { _, id ->
            val value = renderers[id - 100].first
            save("Video", "RenderMode", value, "Renderizador: $value")
        }

        col.addView(TextView(this).apply { textSize = 18f; this.text = "Resolução interna do jogo"; setPadding(0, 32, 0, 8) })
        col.addView(TextView(this).apply { textSize = 14f; this.text = "Uma resolução maior renderiza mais pixels. A nitidez também depende da tela e dos sprites." })
        val curW = VideoCfg.get(text, "Config", "GameWidth")?.toIntOrNull()
        val curH = VideoCfg.get(text, "Config", "GameHeight")?.toIntOrNull()
        val resGroup = RadioGroup(this)
        var resKnown = false
        presets.forEachIndexed { i, p ->
            val rb = RadioButton(this).apply { id = 200 + i; this.text = p.label }
            if (curW == p.width && curH == p.height) { rb.isChecked = true; resKnown = true }
            resGroup.addView(rb)
        }
        col.addView(resGroup)
        if (!resKnown) col.addView(TextView(this).apply { this.text = "Valor atual: ${curW ?: "?"} x ${curH ?: "?"}. Escolha uma opção para trocar." })
        resGroup.setOnCheckedChangeListener { _, id ->
            val p = presets[id - 200]
            val t = VideoCfg.read(cfg) ?: return@setOnCheckedChangeListener
            var n = VideoCfg.set(t, "Config", "GameWidth", p.width.toString())
            n = VideoCfg.set(n, "Config", "GameHeight", p.height.toString())
            // the window of the video mode follows the game's size when the file spells it out
            if (VideoCfg.has(n, "Video", "Width")) n = VideoCfg.set(n, "Video", "Width", p.width.toString())
            if (VideoCfg.has(n, "Video", "Height")) n = VideoCfg.set(n, "Video", "Height", p.height.toString())
            write(n, "Resolução: ${p.width} x ${p.height}")
        }

        col.addView(TextView(this).apply { this.text = "Screen Format"; textSize = 18f; setPadding(0, 32, 0, 8) })
        val format = RadioGroup(this)
        val formats = listOf("Smart Fit", "4:3", "16:9", "19.5:9")
        formats.forEachIndexed { index, label ->
            format.addView(RadioButton(this).apply { id = 300 + index; this.text = label })
        }
        val stored = VideoCfg.get(text, "Video", "AdaptScreen")?.toIntOrNull() ?: 2
        val version = VideoCfg.get(text, "Video", "ScreenFormatVersion")?.toIntOrNull() ?: 1
        val selected = if (version >= 2) stored else when (stored) {
            3 -> 1
            4 -> 2
            6 -> 3
            else -> 0
        }
        format.check(300 + if (selected in formats.indices) selected else 0)
        col.addView(format)
        format.setOnCheckedChangeListener { _, id ->
            var next = VideoCfg.set(text, "Video", "AdaptScreen", (id - 300).toString())
            next = VideoCfg.set(next, "Video", "ScreenFormatVersion", "2")
            write(next, "Screen format saved")
        }

        note = TextView(this).apply { textSize = 14f; setPadding(0, 32, 0, 0) }
        col.addView(note)
    }

    private fun save(group: String, key: String, value: String, ok: String) {
        val t = VideoCfg.read(cfg) ?: return
        write(VideoCfg.set(t, group, key, value), ok)
    }

    private fun write(text: String, ok: String) {
        val err = VideoCfg.write(cfg, text)
        note.text = if (err == null) "Gravado. $ok" else err
    }
}
