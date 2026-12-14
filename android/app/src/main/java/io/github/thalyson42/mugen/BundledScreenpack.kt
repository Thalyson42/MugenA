package io.github.thalyson42.mugen

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.UUID

internal object BundledScreenpack {
    const val ASSET_DIR = "screenpack"
    private val required = listOf(
        "system.def", "system.sff", "system.snd", "fight.def", "glass.def", "glass.sff",
        "hud-v2.def", "hud-v2.sff", "interface.sff", "panes.def"
    )

    /** Stage the bundled pack beside its destination, then activate it only after the copy succeeds. */
    @Synchronized
    fun install(gameDir: File, assetNames: Array<out String>, openAsset: (String) -> InputStream) {
        val data = GameData.child(gameDir, "data") ?: throw IOException("Falta a pasta data.")
        val cfg = GameData.child(data, "mugen.cfg") ?: throw IOException("Falta data/mugen.cfg.")
        val original = VideoCfg.read(cfg) ?: throw IOException("Não consegui ler data/mugen.cfg.")
        val existing = GameData.child(data, "MugenA")
        val target = if (existing != null && !hasRequiredFiles(existing)) {
            // Keep a user's other files intact if they already occupy the standard install path.
            GameData.child(data, "MugenA-Espelho") ?: File(data, "MugenA-Espelho")
        } else {
            existing ?: File(data, "MugenA")
        }
        if (!target.exists()) {
            val missing = listOf("select.def", "fightfx.sff", "fightfx.air", "common.snd")
                .filter { GameData.child(data, it)?.isFile != true }
            if (missing.isNotEmpty()) {
                throw IOException("Arquivos do jogo necessários para o Espelho em data: ${missing.joinToString()}.")
            }
            if (!assetNames.toSet().containsAll(required)) throw IOException("O screenpack do app está incompleto.")
            copyPack(data, target, assetNames, openAsset)
        } else if (!hasRequiredFiles(target)) {
            throw IOException("A pasta ${target.name} já existe e contém uma instalação incompleta.")
        }

        val path = "data/${target.name}"
        val current = VideoCfg.get(original, "Options", "motif")?.trim('"')?.replace('\\', '/')
        val variants = listOf("system.def", "system-64.def", "system-classic.def")
        val alreadyActive = variants.any { def ->
            "$path/$def".equals(current, ignoreCase = true) && GameData.child(target, def)?.isFile == true
        }
        if (alreadyActive) return

        val updated = VideoCfg.set(original, "Options", "motif", "$path/system.def")
        VideoCfg.write(cfg, updated)?.let { throw IOException(it) }
    }

    private fun hasRequiredFiles(dir: File): Boolean =
        dir.isDirectory && required.all { GameData.child(dir, it)?.let { file -> file.isFile && file.length() > 0 } == true }

    private fun copyPack(data: File, target: File, names: Array<out String>, openAsset: (String) -> InputStream) {
        val staging = File(data, ".mugena-${UUID.randomUUID()}")
        if (!staging.mkdir()) throw IOException("Não consegui criar a pasta temporária do screenpack.")
        try {
            for (name in names) {
                openAsset("$ASSET_DIR/$name").use { input ->
                    File(staging, name).outputStream().use { output -> input.copyTo(output) }
                }
            }
            if (!hasRequiredFiles(staging) || target.exists() || !staging.renameTo(target)) {
                throw IOException("Não consegui instalar o screenpack em ${target.absolutePath}.")
            }
        } finally {
            if (staging.exists()) staging.deleteRecursively()
        }
    }
}
