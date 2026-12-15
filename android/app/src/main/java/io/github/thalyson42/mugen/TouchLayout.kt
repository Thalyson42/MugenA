package io.github.thalyson42.mugen

import android.content.SharedPreferences
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/** Positions are fractions of the playable surface. Radius is relative to its short side. */
data class TouchButton(var x: Float, var y: Float, var radius: Float, var actions: List<Int>,
                       var label: String = "") {
    fun text() = label.ifBlank { actions.joinToString("+") { Commands.short(it) } }
}

class TouchLayout(
    var opacity: Float = 1f,
    var padX: Float = .155f,
    var padY: Float = .69f,
    var padRadius: Float = .23f,
    val buttons: MutableList<TouchButton> = mutableListOf()
) {
    fun encode(): String {
        val array = JSONArray()
        for (b in buttons) array.put(JSONObject().put("x", b.x).put("y", b.y)
            .put("radius", b.radius).put("commands", JSONArray(b.actions)).put("label", b.label))
        return JSONObject().put("version", 1).put("opacity", opacity)
            .put("padX", padX).put("padY", padY).put("padRadius", padRadius)
            .put("buttons", array).toString()
    }

    companion object {
        const val LIMIT = 64
        fun decode(text: String): TouchLayout {
            fun JSONObject.number(key: String, low: Float, high: Float) =
                getDouble(key).toFloat().also { require(it in low..high) }
            val o = JSONObject(text)
            require(o.getInt("version") == 1)
            val layout = TouchLayout(o.number("opacity", .3f, 2.5f), o.number("padX", 0f, 1f),
                o.number("padY", 0f, 1f), o.number("padRadius", .08f, .4f))
            val a = o.getJSONArray("buttons")
            require(a.length() <= LIMIT)
            for (i in 0 until a.length()) {
                val b = a.getJSONObject(i)
                val ids = b.getJSONArray("commands")
                require(ids.length() in 1..(Act.COUNT + 1))
                // Keep old presets usable, including macros containing Escape.
                val actions = List(ids.length()) { ids.getInt(it) }
                    .filterNot { it == Commands.OLD_ESC || it == Commands.OLD_CONSOLE }
                if (actions.isEmpty()) continue
                require(actions.distinct().size == actions.size && actions.all {
                    it in Commands.ids && (actions.size == 1 || it < Act.COUNT)
                })
                layout.buttons.add(TouchButton(b.number("x", 0f, 1f), b.number("y", 0f, 1f),
                    b.number("radius", .03f, .24f), actions, b.optString("label").take(8)))
            }
            return layout
        }

        // Convert the old grouped offsets (relative to a 2:1 phone) into independent buttons.
        fun fromLegacy(p: SharedPreferences? = null): TouchLayout {
            fun offset(key: String) = p?.getFloat(key, 0f) ?: 0f
            val s = (p?.getFloat("scale", 1f) ?: 1f).coerceIn(.6f, 1.6f)
            val l = TouchLayout((p?.getFloat("opacity", 1f) ?: 1f).coerceIn(.3f, 2.5f),
                ((.08f + .23f*s)/2 + offset("offx0")).coerceIn(0f,1f),
                (.92f - .23f*s + offset("offy0")).coerceIn(0f,1f), .23f*s)
            fun add(x: Float, y: Float, r: Float, ids: List<Int>, label: String = "") {
                l.buttons.add(TouchButton(x.coerceIn(0f,1f), y.coerceIn(0f,1f), r.coerceIn(.03f,.24f), ids, label))
            }
            val x = .96f - .15f*s + offset("offx1")
            val y = .92f - .1925f*s + offset("offy1")
            for (i in 0..5) add(x + (i%3-1)*.1075f*s, y + (.5f-i/3)*.215f*s, .085f*s, listOf(Act.A+i))
            add(.96f-.055f*s+offset("offx2"), .1f+offset("offy2"), .055f*s, listOf(Act.START))
            if (p?.getBoolean("pausebtn", true) != false)
                add(.31f+offset("offx3"), .1f+offset("offy3"), .052f*s, listOf(Commands.PAUSE))
            if (p != null) for (k in 0 until p.getInt("exn", 0).coerceIn(0,9)) {
                val debugId = p.getInt("exd$k", -1)
                if (debugId + Commands.DEBUG == Commands.OLD_CONSOLE) continue
                val dbg = DebugShortcuts.byId(debugId)
                val mask = p.getInt("exm$k", 0)
                val ids = if (dbg != null) listOf(Commands.DEBUG + dbg.id)
                    else (0..Act.START).filter { mask and (1 shl it) != 0 }.ifEmpty { listOf(Act.A) }
                add(x+(k%3-1)*.1075f*s+offset("exx$k"), y-(1.5f+k/3)*.215f*s+offset("exy$k"),
                    .085f*s*p.getFloat("exs$k", 1f), ids, p.getString("exl$k", "").orEmpty().take(8))
            }
            return l
        }
    }
}

class TouchPresets(private val game: File) {
    private val dir = File(game, "touch controls")

    fun prepare(): Boolean = runCatching {
        dir.canonicalFile.parentFile == game.canonicalFile && (dir.isDirectory || dir.mkdirs())
    }.getOrDefault(false)

    fun valid(name: String) = name.length in 1..48 && name.first() != '.' && name.last() != '.' &&
        name == name.trim() && name.none { it.isISOControl() || it in "/\\:*?\"<>|" }

    fun names(): List<String> = if (!prepare()) emptyList() else dir.listFiles().orEmpty().filter {
        it.isFile && it.extension == "json" && valid(it.nameWithoutExtension)
    }.map { it.nameWithoutExtension }.sortedWith(String.CASE_INSENSITIVE_ORDER)

    private fun file(name: String): File {
        require(valid(name) && prepare())
        val target = File(dir.canonicalFile, "$name.json")
        require(target.canonicalFile == target)
        return target
    }

    fun load(name: String): TouchLayout {
        val f = file(name)
        require(f.length() in 1..65536)
        return TouchLayout.decode(f.readText())
    }

    fun save(name: String, layout: TouchLayout, replace: Boolean) {
        val target = file(name)
        require(replace || !target.exists())
        val temp = File.createTempFile("layout", ".tmp", dir)
        try {
            temp.writeText(layout.encode())
            check(temp.renameTo(target))
        } finally {
            temp.delete()
        }
    }
}
