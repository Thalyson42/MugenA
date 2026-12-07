package io.github.thalyson42.mugen

import android.app.Activity
import android.app.AlertDialog
import android.text.InputFilter
import android.widget.EditText
import android.os.Bundle
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast

/**
 * P10 (D-040): own Kotlin settings screen (the engine's title/keybind screens are drawn by the engine, are touch-hostile
 * and know nothing about pads). Size, opacity, haptics, floating d-pad, layout reset, gamepad remapping (press the
 * wanted pad button) and the list of connected devices. Keyboards are configured in the engine's own key screen
 * (mugen.cfg), which [KeyMap] follows.
 *
 * P13b (D-073): three views of the same screen, picked by [EXTRA_MODE]: everything (the launcher's "Controles"), only the
 * touch controls (the engine's Options > Touch Config) or only the gamepad (Options > Input Config > Joystick Config).
 */
class ControlsActivity : Activity() {
    companion object {
        const val EXTRA_MODE = "mode"
        const val MODE_ALL = 0
        const val MODE_TOUCH = 1
        const val MODE_PAD = 2
    }

    private var waiting = -1                      // Act.* being remapped, or -1
    private val padButtons = arrayOfNulls<Button>(Act.COUNT)
    private var info: TextView? = null
    private var extraBox: LinearLayout? = null
    private var extraAdd: Button? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        InputPrefs.load(this)
        val mode = intent.getIntExtra(EXTRA_MODE, MODE_ALL)
        val showFolder = mode == MODE_ALL
        val showTouch = mode != MODE_PAD
        val showPad = mode != MODE_TOUCH
        title = when (mode) { MODE_TOUCH -> "Controles de toque"; MODE_PAD -> "Controle (gamepad)"; else -> "Controles" }
        val col = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(32, 32, 32, 32) }
        setContentView(ScrollView(this).apply { addView(col) })

        if (showFolder) {
            val folder = TextView(this).apply { textSize = 14f; text = "Pasta do M.U.G.E.N:\n" + GameFolder.current(this@ControlsActivity).absolutePath }
            col.addView(folder)
            col.addView(Button(this).apply {
                text = "Trocar pasta do M.U.G.E.N"
                setOnClickListener {
                    @Suppress("DEPRECATION")
                    startActivityForResult(GameFolder.pickIntent(), 1)
                }
            })
        }

        fun label(t: String) = TextView(this).apply { text = t; textSize = 16f; setPadding(0, 24, 0, 4) }.also { col.addView(it) }

        if (showTouch) {
        label("Tamanho dos controles")
        col.addView(SeekBar(this).apply {
            max = 100
            progress = ((InputPrefs.scale - 0.6f) / 1.0f * 100).toInt()
            setOnSeekBarChangeListener(listener { InputPrefs.scale = 0.6f + it / 100f; InputPrefs.save() })
        })
        label("Opacidade")
        col.addView(SeekBar(this).apply {
            max = 100
            progress = ((InputPrefs.opacity - 0.3f) / 2.2f * 100).toInt()
            setOnSeekBarChangeListener(listener { InputPrefs.opacity = 0.3f + it / 100f * 2.2f; InputPrefs.save() })
        })
        col.addView(CheckBox(this).apply {
            text = "Vibração ao tocar nos botões"; isChecked = InputPrefs.haptics
            setOnCheckedChangeListener { _, v -> InputPrefs.haptics = v; InputPrefs.save() }
        })
        col.addView(CheckBox(this).apply {
            text = "Direcional flutuante (aparece onde o polegar toca)"; isChecked = InputPrefs.floatingPad
            setOnCheckedChangeListener { _, v -> InputPrefs.floatingPad = v; InputPrefs.save() }
        })
        col.addView(CheckBox(this).apply {
            text = "Controles de toque comandam o jogador 2"; isChecked = InputPrefs.overlayPlayer == 1
            setOnCheckedChangeListener { _, v -> InputPrefs.overlayPlayer = if (v) 1 else 0; InputPrefs.save() }
        })
        col.addView(Button(this).apply {
            text = "Restaurar posição dos controles"
            setOnClickListener { InputPrefs.resetLayout(); InputPrefs.save(); text = "Posição restaurada" }
        })
        label("Dica: na partida, segure o botão redondo (canto superior esquerdo) para mover os controles (inclusive os botões extras).")

        label("Botões extras e macros: um botão que aperta várias ações de uma vez (por exemplo A+B, ou ↓+C)")
        extraBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        col.addView(extraBox)
        extraAdd = Button(this).apply {
            text = "Adicionar botão extra"
            setOnClickListener {
                if (InputPrefs.extraCount >= InputPrefs.MAX_EXTRA) {
                    Toast.makeText(this@ControlsActivity, "Máximo de ${InputPrefs.MAX_EXTRA} botões extras", Toast.LENGTH_SHORT).show()
                } else {
                    editExtra(-1)   /* nothing is created until the dialog is saved with at least one action */
                }
            }
        }
        col.addView(extraAdd)
        refreshExtras()
        }

        if (showPad) {
        label("Gamepad: toque numa ação e aperte o botão desejado")
        for (a in 0 until Act.COUNT) {
            if (a <= Act.RIGHT) continue          // d-pad and left stick are fixed
            val b = Button(this).apply { setOnClickListener { waiting = a; refreshPadButtons() } }
            padButtons[a] = b
            col.addView(b)
        }
        col.addView(Button(this).apply {
            text = "Restaurar mapeamento do gamepad"
            setOnClickListener { InputPrefs.resetPadMap(); InputPrefs.save(); waiting = -1; refreshPadButtons() }
        })
        label("Teclado físico: use a tela de teclas do próprio jogo (Configuração).")
        info = label("")
        refreshPadButtons()
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: android.content.Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == 1 && resultCode == RESULT_OK) {
            val err = data?.data?.let { GameFolder.onPicked(this, it) }
            recreate()
            if (err != null) android.widget.Toast.makeText(this, err, android.widget.Toast.LENGTH_LONG).show()
            else android.widget.Toast.makeText(this, "Pasta salva. Volte à tela inicial para jogar.", android.widget.Toast.LENGTH_LONG).show()
        }
    }

    /** Rebuilds the list of extra buttons (P13b, D-074). */
    private fun refreshExtras() {
        val box = extraBox ?: return
        box.removeAllViews()
        for (k in 0 until InputPrefs.extraCount) {
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            row.addView(TextView(this).apply {
                text = "Botão ${k + 1}: " + InputPrefs.extraText(k)
                textSize = 16f
                setPadding(0, 16, 16, 16)
            }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
            row.addView(Button(this).apply { text = "Editar"; setOnClickListener { editExtra(k) } })
            row.addView(Button(this).apply { text = "Remover"; setOnClickListener { InputPrefs.removeExtra(k); refreshExtras() } })
            box.addView(row)
        }
        extraAdd?.isEnabled = InputPrefs.extraCount < InputPrefs.MAX_EXTRA
    }

    /** Dialog of one extra button: which actions it presses, its name and its size. */
    private fun editExtra(k: Int) {
        val isNew = k < 0
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(40, 24, 40, 0) }
        val checks = ArrayList<CheckBox>()
        for (a in 0 until InputPrefs.EXTRA_ACTS) {
            val cb = CheckBox(this).apply { text = Act.NAMES[a]; isChecked = !isNew && (InputPrefs.exMask[k] and (1 shl a)) != 0 }
            checks.add(cb)
            box.addView(cb)
        }
        val name = EditText(this).apply {
            hint = "Nome (vazio = automático; até 4 letras)"
            setText(if (isNew) "" else InputPrefs.exLabel[k])
            filters = arrayOf(InputFilter.LengthFilter(4))
        }
        box.addView(name)
        box.addView(TextView(this).apply { text = "Tamanho"; setPadding(0, 16, 0, 0) })
        val size = SeekBar(this).apply {
            max = 100
            progress = (((if (isNew) 1f else InputPrefs.exScale[k]) - 0.6f) * 100).toInt()
        }
        box.addView(size)
        val dlg = AlertDialog.Builder(this)
            .setTitle(if (isNew) "Novo botão extra" else "Botão extra ${k + 1}")
            .setView(ScrollView(this).apply { addView(box) })
            .setPositiveButton("Salvar", null)
            .setNegativeButton("Cancelar", null)
            .create()
        dlg.setOnShowListener {
            dlg.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
                var m = 0
                for (i in checks.indices) if (checks[i].isChecked) m = m or (1 shl i)
                if (m == 0) {
                    Toast.makeText(this, "Marque pelo menos uma ação", Toast.LENGTH_SHORT).show()
                    return@setOnClickListener
                }
                val idx = if (isNew) InputPrefs.addExtra() else k
                if (idx >= 0) {
                    InputPrefs.exMask[idx] = m
                    InputPrefs.exLabel[idx] = name.text.toString().trim()
                    InputPrefs.exScale[idx] = 0.6f + size.progress / 100f
                    InputPrefs.save()
                }
                refreshExtras()
                dlg.dismiss()
            }
        }
        dlg.show()
    }

    private fun listener(f: (Int) -> Unit) = object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(s: SeekBar, p: Int, user: Boolean) { if (user) f(p) }
        override fun onStartTrackingTouch(s: SeekBar) {}
        override fun onStopTrackingTouch(s: SeekBar) {}
    }

    private fun refreshPadButtons() {
        for (a in 0 until Act.COUNT) {
            val b = padButtons[a] ?: continue
            b.text = Act.NAMES[a] + ": " + if (waiting == a) "aperte um botão..." else KeyEvent.keyCodeToString(InputPrefs.padMap[a]).removePrefix("KEYCODE_")
        }
        info?.text = "Dispositivos: " + GamepadInput.describe() + "\nTeclas lidas do mugen.cfg: " + KeyMap.description
    }

    override fun dispatchKeyEvent(e: KeyEvent): Boolean {
        if (waiting >= 0 && e.action == KeyEvent.ACTION_DOWN && e.repeatCount == 0 && GamepadInput.isPad(e.source) &&
            e.keyCode != KeyEvent.KEYCODE_BACK) {
            InputPrefs.padMap[waiting] = e.keyCode
            InputPrefs.save()
            waiting = -1
            refreshPadButtons()
            return true
        }
        return super.dispatchKeyEvent(e)
    }

    override fun onGenericMotionEvent(e: MotionEvent): Boolean = super.onGenericMotionEvent(e)
}
