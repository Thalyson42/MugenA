package io.github.thalyson42.mugen

import java.io.File
import java.io.IOException

/**
 * P11 M11.1 (D-061): reads and changes single keys of `data/mugen.cfg` without touching the rest of the file: other
 * keys, comments, blank lines, the line endings (LF or CRLF) and the ISO-8859-1 bytes stay as they were. Groups and keys
 * are matched ignoring case, as the engine's Ini does.
 */
object VideoCfg {
    // The engine accepts UTF-8 BOMs even when the rest of the file is read as raw bytes.
    private const val BOM = "\u00ef\u00bb\u00bf"

    fun file(gameDir: File) = File(gameDir, "data/mugen.cfg")

    /** The value of [key] in [group] (text after '=', without a ';' comment), or null when the key is not there. */
    fun get(text: String, group: String, key: String): String? {
        var inGroup = false
        for (raw in text.removePrefix(BOM).split("\n")) {
            val t = raw.substringBefore(';').trim()
            if (t.startsWith("[")) {
                if (inGroup) return null
                inGroup = t.trim('[', ']', ' ').equals(group, ignoreCase = true)
                continue
            }
            if (!inGroup) continue
            val eq = t.indexOf('=')
            if (eq > 0 && t.substring(0, eq).trim().equals(key, ignoreCase = true)) return t.substring(eq + 1).trim()
        }
        return null
    }

    /** True when [key] exists in [group]. */
    fun has(text: String, group: String, key: String) = get(text, group, key) != null

    /**
     * [text] with [key] in [group] set to [value]: the existing line is rewritten (a trailing ';' comment is kept); a new
     * key goes after the last entry of the group; a missing group is appended at the end.
     */
    fun set(text: String, group: String, key: String, value: String): String {
        val crlf = text.contains("\r\n")
        val cr = if (crlf) "\r" else ""
        val lines = text.split("\n").toMutableList()
        var groupStart = -1
        var lastInGroup = -1
        var inGroup = false
        for (i in lines.indices) {
            val line = if (i == 0) lines[i].removePrefix(BOM) else lines[i]
            val t = line.substringBefore(';').trim()
            if (t.startsWith("[")) {
                if (inGroup) break
                inGroup = t.trim('[', ']', ' ').equals(group, ignoreCase = true)
                if (inGroup) { groupStart = i; lastInGroup = i }
                continue
            }
            if (!inGroup) continue
            if (t.isNotEmpty()) lastInGroup = i
            val eq = t.indexOf('=')
            if (eq > 0 && t.substring(0, eq).trim().equals(key, ignoreCase = true)) {
                val body = lines[i].removeSuffix("\r")
                val semi = body.indexOf(';')
                val comment = if (semi >= 0) " " + body.substring(semi) else ""
                val keyText = body.substring(0, body.indexOf('=')).trimEnd()
                lines[i] = "$keyText = $value$comment$cr"
                return lines.joinToString("\n")
            }
        }
        if (groupStart >= 0) {
            lines.add(lastInGroup + 1, "$key = $value$cr")
        } else {
            while (lines.isNotEmpty() && lines.last().isBlank()) lines.removeAt(lines.size - 1)
            lines.add("")
            lines.add("[$group]$cr")
            lines.add("$key = $value$cr")
            lines.add("")
        }
        return lines.joinToString("\n")
    }

    /** Reads the file as ISO-8859-1 (the engine's bytes); null when it can't be read. */
    fun read(f: File): String? = try { f.readText(Charsets.ISO_8859_1) } catch (e: Exception) { null }

    /** Writes [text] through a temporary file, keeping a copy of the first version as `mugen.cfg.bak`; null when it worked, else the error. */
    fun write(f: File, text: String): String? = try {
        val bak = File(f.parentFile, f.name + ".bak")
        if (!bak.exists() && f.exists()) f.copyTo(bak)
        val tmp = File.createTempFile(f.name, ".tmp", f.parentFile)
        try {
            tmp.writeText(text, Charsets.ISO_8859_1)
            if (!tmp.renameTo(f)) throw IOException("Não consegui substituir ${f.name}.")
        } finally {
            if (tmp.exists()) tmp.delete()
        }
        null
    } catch (e: Exception) {
        "Não consegui gravar ${f.name}: $e"
    }
}
