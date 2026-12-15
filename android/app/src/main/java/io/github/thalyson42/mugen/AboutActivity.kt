package io.github.thalyson42.mugen

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.graphics.Typeface
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/**
 * P12 M12.3 (D-066): "Sobre": app version, what the project is, the source code link and the third-party licenses
 * (assets/licenses.txt, generated at build time from THIRD-PARTY-NOTICES.md and third_party/).
 */
class AboutActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val version = try { packageManager.getPackageInfo(packageName, 0).versionName } catch (_: Exception) { "?" }
        val col = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(32, 32, 32, 32) }
        col.addView(TextView(this).apply { textSize = 26f; text = "MugenA $version" })
        col.addView(TextView(this).apply {
            textSize = 15f
            setPadding(0, 16, 0, 16)
            text = "Port Android do mugen-unleashed, uma reconstrução em C do motor M.U.G.E.N 1.1 Beta 1 (arm64-v8a).\n\n" +
                "O app não traz nenhum dado do jogo: você usa a sua própria cópia do M.U.G.E.N. M.U.G.E.N é marca da Elecbyte; " +
                "este projeto não é afiliado nem endossado por ela.\n\n" +
                "Portions of this software are copyright © 2026 The FreeType Project (www.freetype.org). All rights reserved."
        })
        col.addView(Button(this).apply {
            text = "Código-fonte (GitHub)"
            setOnClickListener {
                try { startActivity(Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/Thalyson42/MugenA"))) } catch (_: Exception) { }
            }
        })
        col.addView(TextView(this).apply { textSize = 18f; text = "Licenças de terceiros"; setPadding(0, 24, 0, 8) })
        val licenses = try { assets.open("licenses.txt").use { it.readBytes().toString(Charsets.UTF_8) } } catch (e: Exception) { "Não consegui ler as licenças: $e" }
        col.addView(TextView(this).apply {
            textSize = 11f
            typeface = Typeface.MONOSPACE
            setTextIsSelectable(true)
            text = licenses
        })
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; addView(col) })
    }
}
