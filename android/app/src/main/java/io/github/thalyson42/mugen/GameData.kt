package io.github.thalyson42.mugen

import java.io.File

/**
 * P11 (D-043): what a usable M.U.G.E.N folder looks like, checked on the app's data folder (D-005). Names are compared
 * ignoring case, like the engine's path resolver does on case-sensitive storage.
 */
object GameData {
    /** Folders the engine needs next to `data`. */
    private val DIRS = arrayOf("data", "chars", "stages", "sound", "font")

    class Report(val ok: Boolean, val message: String)

    internal fun child(dir: File, name: String): File? =
        dir.listFiles()?.firstOrNull { it.name.equals(name, ignoreCase = true) }

    /** True when [dir] looks like the root of a M.U.G.E.N install (has `data/mugen.cfg` or `data/system.def`). */
    fun isRoot(dir: File): Boolean {
        val data = child(dir, "data") ?: return false
        return data.isDirectory && (child(data, "mugen.cfg") != null || child(data, "system.def") != null)
    }

    fun validate(dir: File): Report {
        if (!dir.isDirectory) return Report(false, "Game folder not found: ${dir.absolutePath}")
        val missing = DIRS.filter { child(dir, it)?.isDirectory != true }
        if (missing.isNotEmpty()) return Report(false, "Missing folders: ${missing.joinToString(", ")}")
        val data = child(dir, "data")!!
        if (child(data, "mugen.cfg")?.isFile != true) return Report(false, "Missing file: data/mugen.cfg")
        if (child(data, "system.def")?.isFile != true) return Report(false, "Missing file: data/system.def")
        val chars = child(dir, "chars")!!.listFiles()?.count { it.isDirectory } ?: 0
        val stages = child(dir, "stages")!!.listFiles()?.count { it.name.endsWith(".def", ignoreCase = true) } ?: 0
        if (chars == 0) return Report(false, "Add at least one character folder to chars.")
        if (stages == 0) return Report(false, "Add at least one .def file to stages.")
        val fighters = if (chars == 1) "1 character" else "$chars characters"
        val arenas = if (stages == 1) "1 stage" else "$stages stages"
        return Report(true, "$fighters  •  $arenas")
    }
}
