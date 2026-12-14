package io.github.thalyson42.mugen

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.UUID

internal object BundledScreenpack {
    const val ASSET_DIR = "screenpack"
    private const val REVISION_ASSET = "espelho-revision.txt"
    private const val REVISION_FILE = ".mugena-espelho-revision"
    private const val BACKUPS = ".mugena-screenpack-backups"
    private val packFolders = listOf("MugenA", "MugenA-Espelho")
    private val variants = listOf("system.def", "system-64.def", "system-classic.def")
    private val revisionFormat = Regex("[0-9a-f]{64}")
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
        val folders = packFolders.map { recoverPack(data, it) }
        val current = VideoCfg.get(original, "Options", "motif")?.trim('"')?.replace('\\', '/')
        val target = folders.firstOrNull { isEspelho(it) && usesPack(current, it) }
            ?: folders.firstOrNull { isEspelho(it) || !it.exists() }
            ?: throw IOException("As pastas MugenA e MugenA-Espelho já estão ocupadas por outros arquivos.")
        val revision = bundledRevision(openAsset)
        if (!target.exists()) {
            val missing = listOf("select.def", "fightfx.sff", "fightfx.air", "common.snd")
                .filter { GameData.child(data, it)?.isFile != true }
            if (missing.isNotEmpty()) {
                throw IOException("Arquivos do jogo necessários para o Espelho em data: ${missing.joinToString()}.")
            }
            copyPack(target, revision, assetNames, openAsset)
        } else {
            updatePack(target, revision, assetNames, openAsset)
        }

        if (usesPack(current, target)) return
        val updated = VideoCfg.set(original, "Options", "motif", "data/${target.name}/system.def")
        VideoCfg.write(cfg, updated)?.let { throw IOException(it) }
    }

    /** Update installed Espelho folders without changing which motif is active. */
    @Synchronized
    fun updateInstalled(gameDir: File, assetNames: Array<out String>, openAsset: (String) -> InputStream) {
        val data = GameData.child(gameDir, "data") ?: return
        val installed = packFolders.map { recoverPack(data, it) }.filter(::isEspelho)
        if (installed.isEmpty()) return
        val revision = bundledRevision(openAsset)
        for (target in installed) updatePack(target, revision, assetNames, openAsset)
    }

    private fun bundledRevision(openAsset: (String) -> InputStream): String =
        openAsset("$ASSET_DIR/$REVISION_ASSET").bufferedReader().use { it.readText().trim() }
            .also { if (!revisionFormat.matches(it)) throw IOException("Versão do screenpack inválida.") }

    private fun usesPack(motif: String?, dir: File): Boolean =
        variants.any { def ->
            "data/${dir.name}/$def".equals(motif, ignoreCase = true) && GameData.child(dir, def)?.isFile == true
        }

    private fun installedRevision(dir: File): String? =
        VideoCfg.read(File(dir, REVISION_FILE))?.trim()?.takeIf(revisionFormat::matches)

    private fun isEspelho(dir: File): Boolean {
        if (!dir.isDirectory) return false
        if (installedRevision(dir) != null) return true
        // Older installs have no revision file. Identify the original pack by its DEF.
        return variants.any { name ->
            val text = GameData.child(dir, name)?.let(VideoCfg::read) ?: return@any false
            VideoCfg.get(text, "Info", "name")?.trim('"') == "MugenA - Espelho" &&
                VideoCfg.get(text, "Info", "author")?.trim('"') == "MugenA"
        }
    }

    private fun backupPath(target: File): File = File(File(target.parentFile, BACKUPS), target.name.lowercase())

    private fun updateMarker(backup: File): File = File(backup.parentFile, backup.name + ".updating")

    private fun recoverPack(data: File, name: String): File {
        var target = GameData.child(data, name) ?: File(data, name)
        val backup = backupPath(target)
        val pending = updateMarker(backup)
        if (pending.isFile) {
            if (!target.exists()) {
                val originalName = pending.readText()
                if (name.equals(originalName, ignoreCase = true)) target = File(data, originalName)
                if (!isEspelho(backup) || !backup.renameTo(target)) {
                    throw IOException("Não consegui recuperar a versão anterior em ${target.absolutePath}.")
                }
            }
            pending.delete()
        }
        return target
    }

    private fun updatePack(target: File, revision: String, names: Array<out String>, openAsset: (String) -> InputStream) {
        if (installedRevision(target) != revision || !hasRequiredFiles(target)) {
            copyPack(target, revision, names, openAsset, backupPath(target))
        }
    }

    private fun hasRequiredFiles(dir: File): Boolean =
        dir.isDirectory && required.all { GameData.child(dir, it)?.let { file -> file.isFile && file.length() > 0 } == true }

    private fun copyPack(
        target: File, revision: String, names: Array<out String>, openAsset: (String) -> InputStream, backup: File? = null
    ) {
        val files = names.filter { it != REVISION_ASSET }
        if (!files.containsAll(required)) throw IOException("O screenpack do app está incompleto.")
        val staging = File(target.parentFile, ".mugena-${UUID.randomUUID()}")
        if (!staging.mkdir()) throw IOException("Não consegui criar a pasta temporária do screenpack.")
        try {
            for (name in files) {
                openAsset("$ASSET_DIR/$name").use { input ->
                    File(staging, name).outputStream().use { output -> input.copyTo(output) }
                }
            }
            if (!hasRequiredFiles(staging)) throw IOException("A cópia do screenpack está incompleta.")
            File(staging, REVISION_FILE).writeText(revision + "\n")
            if (backup != null) {
                val replaced = files.map { it.lowercase() }.toSet() + REVISION_FILE
                val extras = target.listFiles() ?: throw IOException("Não consegui ler ${target.absolutePath}.")
                for (file in extras) {
                    if (file.name.lowercase() !in replaced) file.copyRecursively(File(staging, file.name))
                }
                val backupDir = backup.parentFile!!
                if (!backupDir.isDirectory && !backupDir.mkdir()) throw IOException("Não consegui criar a pasta de backup.")
                if (backup.exists() && (!isEspelho(backup) || !backup.deleteRecursively())) {
                    throw IOException("Não consegui liberar o backup anterior em ${backup.absolutePath}.")
                }
                updateMarker(backup).writeText(target.name)
                if (!target.renameTo(backup)) throw IOException("Não consegui guardar a versão anterior do Espelho.")
            } else if (target.exists()) {
                throw IOException("A pasta ${target.absolutePath} já existe.")
            }
            if (!staging.renameTo(target)) {
                if (backup != null && !backup.renameTo(target)) {
                    throw IOException("Não consegui restaurar o Espelho. A versão anterior está em ${backup.absolutePath}.")
                }
                throw IOException("Não consegui instalar o screenpack em ${target.absolutePath}.")
            }
        } finally {
            if (backup != null && target.exists()) updateMarker(backup).delete()
            if (staging.exists()) staging.deleteRecursively()
        }
    }
}
