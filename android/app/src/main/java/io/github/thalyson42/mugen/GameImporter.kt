package io.github.thalyson42.mugen

import android.content.ContentResolver
import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import android.util.Log
import java.io.File
import java.io.FileOutputStream

/**
 * P11 (D-043, D-005 (A)): copies a M.U.G.E.N folder chosen with the system folder picker (SAF) into the app's data
 * folder, where `fopen` can read it. One import at a time, on a background thread; the UI polls [state].
 *
 * Resumable: a file that already exists with the same size is skipped, and a file is written as `name.part` and renamed
 * when complete, so an interrupted copy (the process may die in the background) is continued by choosing the folder again.
 * Never overwrites `data/mugen.cfg` or `data/save` (the player's own settings and records) when they already exist,
 * and never deletes anything.
 */
object GameImporter {
    private const val TAG = "mugen-import"

    class State(
        val running: Boolean,
        val phase: String,          // human readable
        val filesDone: Int,
        val filesTotal: Int,
        val bytesDone: Long,
        val bytesTotal: Long,
        val finished: Boolean,      // the last run ended (ok or not)
        val error: String?
    )

    @Volatile var state = State(false, "", 0, 0, 0, 0, false, null)
        private set
    @Volatile private var cancel = false

    fun cancel() { cancel = true }

    private class Entry(val id: String, val name: String, val isDir: Boolean, val size: Long)

    private fun list(cr: ContentResolver, tree: Uri, parentId: String): List<Entry> {
        val uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId)
        val out = ArrayList<Entry>()
        val cols = arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE
        )
        cr.query(uri, cols, null, null, null)?.use { c ->
            while (c.moveToNext()) {
                val mime = c.getString(2) ?: ""
                out.add(Entry(c.getString(0), c.getString(1) ?: continue, mime == DocumentsContract.Document.MIME_TYPE_DIR,
                    if (c.isNull(3)) -1L else c.getLong(3)))
            }
        }
        return out
    }

    /** Start copying [tree] into [dest]. Returns false when an import is already running. */
    @Synchronized
    fun start(context: Context, tree: Uri, dest: File): Boolean {
        if (state.running) return false
        cancel = false
        state = State(true, "Procurando a pasta do jogo...", 0, 0, 0, 0, false, null)
        val cr = context.applicationContext.contentResolver
        Thread({ run(cr, tree, dest) }, "mugen-import").start()
        return true
    }

    private fun upd(phase: String, fd: Int, ft: Int, bd: Long, bt: Long) {
        state = State(true, phase, fd, ft, bd, bt, false, null)
    }

    private fun run(cr: ContentResolver, tree: Uri, dest: File) {
        try {
            var rootId = DocumentsContract.getTreeDocumentId(tree)
            // the user may pick the folder that CONTAINS the game: go down one level when `data` is not here
            var top = list(cr, tree, rootId)
            if (top.none { it.isDir && it.name.equals("data", true) }) {
                val sub = top.filter { it.isDir }.firstOrNull { d ->
                    list(cr, tree, d.id).any { it.isDir && it.name.equals("data", true) }
                }
                if (sub != null) {
                    rootId = sub.id
                    top = list(cr, tree, rootId)
                }
            }
            if (top.none { it.isDir && it.name.equals("data", true) }) {
                finish("Essa pasta não parece ser um M.U.G.E.N (não achei a pasta \"data\").")
                return
            }
            // pass 1: the files to copy, with sizes
            class Job(val id: String, val rel: String, val size: Long)
            val jobs = ArrayList<Job>()
            var bytes = 0L
            val stack = ArrayDeque<Pair<String, String>>()
            stack.addLast(rootId to "")
            while (stack.isNotEmpty()) {
                if (cancel) { finish("Cancelado."); return }
                val (id, rel) = stack.removeLast()
                for (e in list(cr, tree, id)) {
                    val r = if (rel.isEmpty()) e.name else "$rel/${e.name}"
                    if (e.isDir) stack.addLast(e.id to r) else {
                        if (e.name.equals("mugen.log", true)) continue
                        jobs.add(Job(e.id, r, e.size))
                        bytes += maxOf(0L, e.size)
                    }
                }
                upd("Contando arquivos... ${jobs.size}", 0, 0, 0, 0)
            }
            // pass 2: copy
            var fd = 0
            var bd = 0L
            val buf = ByteArray(256 * 1024)
            for (j in jobs) {
                if (cancel) { finish("Cancelado. Escolha a pasta de novo para continuar de onde parou."); return }
                val out = File(dest, j.rel)
                val low = j.rel.lowercase()
                val keep = out.exists() && (low == "data/mugen.cfg" || low.startsWith("data/save/"))
                if (keep || (out.exists() && j.size >= 0 && out.length() == j.size)) {
                    fd++; bd += maxOf(0L, j.size)
                    continue
                }
                out.parentFile?.mkdirs()
                val part = File(out.path + ".part")
                val docUri = DocumentsContract.buildDocumentUriUsingTree(tree, j.id)
                cr.openInputStream(docUri)?.use { input ->
                    FileOutputStream(part).use { os ->
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            os.write(buf, 0, n)
                            bd += n
                            if (cancel) break
                        }
                    }
                } ?: throw java.io.IOException("não consegui abrir ${j.rel}")
                if (cancel) { part.delete(); finish("Cancelado. Escolha a pasta de novo para continuar de onde parou."); return }
                out.delete()
                if (!part.renameTo(out)) throw java.io.IOException("não consegui gravar ${j.rel}")
                fd++
                upd("Copiando: ${j.rel}", fd, jobs.size, bd, bytes)
            }
            Log.i(TAG, "import done: $fd files, $bd bytes")
            finish(null)
        } catch (t: Throwable) {
            Log.e(TAG, "import failed", t)
            finish("Erro: ${t.message ?: t.javaClass.simpleName}. Escolha a pasta de novo para continuar.")
        }
    }

    private fun finish(error: String?) {
        val s = state
        state = State(false, if (error == null) "Pronto" else "", s.filesDone, s.filesTotal, s.bytesDone, s.bytesTotal, true, error)
    }
}
