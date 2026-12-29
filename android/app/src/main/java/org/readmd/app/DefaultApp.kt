package org.readmd.app

import android.app.Activity
import android.app.AlertDialog
import android.content.ContentProvider
import android.content.ContentValues
import android.content.Intent
import android.content.pm.PackageManager
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.provider.Settings
import java.io.File

/**
 * Android has no setting an app can open to become the default for a file type.
 * The reader picks "Always" in the "Open with" sheet, so ReadMD brings that
 * sheet up with a small welcome file.
 */
object DefaultApp {
    private const val TYPE = "text/markdown"

    private fun open() = Intent(Intent.ACTION_VIEW)
        .setDataAndType(Uri.parse("content://org.readmd.app.welcome/Welcome.md"), TYPE)
        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)

    /** The package that opens .md files now, or null if Android would ask. */
    private fun current(activity: Activity): String? {
        val found = activity.packageManager.resolveActivity(open(), PackageManager.MATCH_DEFAULT_ONLY) ?: return null
        return found.activityInfo.packageName.takeIf { it != "android" }
    }

    /** Asked on the first start where another app, or none, opens .md files. */
    fun askOnce(activity: Activity, prefs: Prefs) {
        if (prefs.askedDefault || current(activity) == activity.packageName) return
        prefs.askedDefault = true
        AlertDialog.Builder(activity)
            .setTitle(R.string.default_question)
            .setMessage(R.string.default_later)
            .setPositiveButton(R.string.yes) { _, _ -> choose(activity) }
            .setNegativeButton(R.string.no, null)
            .show()
    }

    fun choose(activity: Activity) {
        val other = current(activity)
        val message = when (other) {
            activity.packageName -> activity.getString(R.string.default_done)
            null -> activity.getString(R.string.default_steps)
            else -> activity.getString(R.string.default_other, nameOf(activity, other))
        }
        val dialog = AlertDialog.Builder(activity).setTitle(R.string.default_title).setMessage(message)
        when (other) {
            activity.packageName -> dialog.setPositiveButton(android.R.string.ok, null)
            null -> dialog.setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.continue_) { _, _ -> runCatching { activity.startActivity(open()) } }
            else -> dialog.setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.open_settings) { _, _ ->
                    val page = Uri.fromParts("package", other, null)
                    runCatching { activity.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, page)) }
                }
        }
        dialog.show()
    }

    private fun nameOf(activity: Activity, name: String) = runCatching {
        val manager = activity.packageManager
        manager.getApplicationLabel(manager.getApplicationInfo(name, 0)).toString()
    }.getOrDefault(name)
}

/** Serves the welcome file, only to whoever ReadMD hands it to. */
class WelcomeProvider : ContentProvider() {
    override fun onCreate() = true

    override fun getType(uri: Uri) = "text/markdown"

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        val file = File(context!!.cacheDir, "Welcome.md")
        file.writeText(context!!.getString(R.string.welcome_file))
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY)
    }

    override fun query(uri: Uri, projection: Array<String>?, selection: String?, args: Array<String>?, sort: String?): Cursor =
        MatrixCursor(arrayOf(OpenableColumns.DISPLAY_NAME)).apply { addRow(arrayOf("Welcome.md")) }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = null

    override fun delete(uri: Uri, selection: String?, args: Array<String>?) = 0

    override fun update(uri: Uri, values: ContentValues?, selection: String?, args: Array<String>?) = 0
}
