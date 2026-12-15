package io.github.thalyson42.mugen

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.UUID

internal object BundledScreenpack {
    const val ASSET_DIR = "screenpack"
    private const val REVISION_ASSET = "espelho-revision.txt"
    private const val REVISION_FILE = ".mugena-espelho-revision"
    private const val STAGED_UPDATE = ".mugena-espelho-update"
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
        val folders = packFolders.map { GameData.child(data, it) ?: File(data, it) }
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
        val installed = packFolders.mapNotNull { GameData.child(data, it) }.filter(::isEspelho)
        if (installed.isEmpty()) return
        val revision = bundledRevision(openAsset)
        for (target in installed) updatePack(target, revision, assetNames, openAsset)
    }

    fun activeUpdatePending(gameDir: File): Boolean {
        val data = GameData.child(gameDir, "data") ?: return false
        val cfg = GameData.child(data, "mugen.cfg")?.let(VideoCfg::read) ?: return false
        val motif = VideoCfg.get(cfg, "Options", "motif")?.trim('"')?.replace('\\', '/') ?: return false
        return packFolders.mapNotNull { GameData.child(data, it) }.any { target ->
            variants.any { "data/${target.name}/$it".equals(motif, ignoreCase = true) } &&
                installedRevision(File(target, STAGED_UPDATE)) != null
        }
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

    private fun updatePack(target: File, revision: String, names: Array<out String>, openAsset: (String) -> InputStream) {
        val staging = File(target, STAGED_UPDATE)
        if (installedRevision(staging) != null) applyUpdate(staging, target)
        if (staging.exists() && !staging.deleteRecursively()) {
            throw IOException("Não consegui liberar a pasta temporária ${staging.absolutePath}.")
        }
        if (installedRevision(target) == revision && hasRequiredFiles(target)) return

        if (!staging.mkdir()) throw IOException("Não consegui criar a pasta temporária do Espelho.")
        try {
            prepareFiles(staging, revision, names, openAsset)
        } catch (e: Exception) {
            staging.deleteRecursively()
            throw e
        }
        applyUpdate(staging, target)
    }

    private fun applyUpdate(staging: File, target: File) {
        // Each rename replaces one file. Keep the revision staged until they all succeed,
        // so an interrupted update can resume from the files that are still here.
        val files = staging.listFiles()?.filter { it.name != REVISION_FILE }
            ?: throw IOException("Não consegui ler a atualização do Espelho.")
        val replacements = files.map { file -> file to (GameData.child(target, file.name) ?: File(target, file.name)) }
        for ((file, destination) in replacements) {
            if (!file.isFile || destination.isDirectory) {
                throw IOException("Não consegui atualizar ${destination.absolutePath}.")
            }
        }
        for ((file, destination) in replacements) {
            if (!file.renameTo(destination)) throw IOException("Não consegui atualizar ${destination.absolutePath}.")
        }
        if (!hasRequiredFiles(target) || !File(staging, REVISION_FILE).renameTo(File(target, REVISION_FILE))) {
            throw IOException("Não consegui concluir a atualização do Espelho.")
        }
        staging.delete()
    }

    private fun hasRequiredFiles(dir: File): Boolean =
        dir.isDirectory && required.all { GameData.child(dir, it)?.let { file -> file.isFile && file.length() > 0 } == true }

    private fun copyPack(
        target: File, revision: String, names: Array<out String>, openAsset: (String) -> InputStream
    ) {
        val staging = File(target.parentFile, ".mugena-${UUID.randomUUID()}")
        if (!staging.mkdir()) throw IOException("Não consegui criar a pasta temporária do screenpack.")
        try {
            prepareFiles(staging, revision, names, openAsset)
            if (target.exists() || !staging.renameTo(target)) {
                throw IOException("Não consegui instalar o screenpack em ${target.absolutePath}.")
            }
        } finally {
            if (staging.exists()) staging.deleteRecursively()
        }
    }

    private fun prepareFiles(staging: File, revision: String, names: Array<out String>, openAsset: (String) -> InputStream) {
        val files = names.filter { it != REVISION_ASSET }
        if (!files.containsAll(required)) throw IOException("O screenpack do app está incompleto.")
        for (name in files) {
            openAsset("$ASSET_DIR/$name").use { input ->
                File(staging, name).outputStream().use { output -> input.copyTo(output) }
            }
        }
        if (!hasRequiredFiles(staging)) throw IOException("A cópia do screenpack está incompleta.")
        File(staging, REVISION_FILE).writeText(revision + "\n")
    }
}
