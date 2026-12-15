package io.github.thalyson42.mugen

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.DocumentsContract
import android.provider.Settings
import java.io.File

/**
 * P11 (D-044): where the game's files are. The app runs INSIDE the folder the user picked (internal storage or SD card):
 * its path is the engine's current directory, so `data/mugen.cfg`, `chars/...` and `mugen.log` are read and written there
 * as on Windows. A plain path (not a SAF document) is what `fopen` needs, so outside the app's own folder the app needs the
 * "all files access" permission (Android 11+) or the storage permission (Android 10 and older).
 */
object GameFolder {
    private const val PREFS = "mugen-game"
    private const val KEY = "path"
    const val REQ_PERMISSION = 2

    /** The app's own folder (D-005); the default when no folder was picked, it needs no permission. */
    fun appDir(c: Context): File = c.getExternalFilesDir(null) ?: c.filesDir

    private fun saved(c: Context): File? =
        c.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString(KEY, null)?.let { File(it) }

    /** The folder the engine runs in: the picked one, else the app's own. */
    fun current(c: Context): File = saved(c) ?: appDir(c)

    fun hasSelection(c: Context): Boolean = saved(c) != null

    fun save(c: Context, dir: File) {
        c.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString(KEY, dir.absolutePath).apply()
    }

    private fun inside(dir: File, parent: File?): Boolean {
        if (parent == null) return false
        return try {
            dir.canonicalPath == parent.canonicalPath || dir.canonicalPath.startsWith(parent.canonicalPath + "/")
        } catch (e: Exception) {
            false
        }
    }

    /** True when reading/writing [dir] needs the storage permission (it is not under the app's own folders). */
    fun needsPermission(c: Context, dir: File): Boolean =
        !inside(dir, c.getExternalFilesDir(null)) && !inside(dir, c.filesDir)

    fun hasPermission(c: Context): Boolean =
        if (Build.VERSION.SDK_INT >= 30) Environment.isExternalStorageManager()
        else c.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED

    /** Android 11+: the system screen where the user turns on "all files access" for this app; null before that. */
    fun permissionIntent(c: Context): Intent? =
        if (Build.VERSION.SDK_INT >= 30)
            Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + c.packageName))
        else null

    /** `content://com.android.externalstorage.documents/tree/primary%3AMUGEN` -> `/storage/emulated/0/MUGEN`; null for other providers. */
    fun treeToPath(tree: Uri): File? {
        if (tree.authority != "com.android.externalstorage.documents") return null
        val id = try { DocumentsContract.getTreeDocumentId(tree) } catch (e: Exception) { return null }
        val colon = id.indexOf(':')
        if (colon < 0) return null
        val vol = id.substring(0, colon)
        val rel = id.substring(colon + 1)
        val base = if (vol == "primary") Environment.getExternalStorageDirectory() else File("/storage/$vol")
        return if (rel.isEmpty()) base else File(base, rel)
    }

    /** The folder itself, or its only subfolder that holds the game (the user picked the parent of the M.U.G.E.N folder). */
    internal fun findRoot(dir: File): File {
        if (GameData.isRoot(dir)) return dir
        val subs = dir.listFiles()?.filter { it.isDirectory && GameData.isRoot(it) } ?: emptyList()
        return if (subs.size == 1) subs[0] else dir
    }

    /** Saves the folder picked with the system picker. Returns an error text, or null when saved. */
    fun onPicked(c: Context, tree: Uri): String? {
        val dir = treeToPath(tree)
            ?: return "Escolha uma pasta do armazenamento interno ou do cartão SD (não de \"Downloads\" de outro app ou da nuvem)."
        save(c, findRoot(dir))
        return null
    }

    fun pickIntent(): Intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
}
