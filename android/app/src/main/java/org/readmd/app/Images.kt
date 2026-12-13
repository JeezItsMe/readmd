package org.readmd.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import android.util.Base64
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream
import java.util.concurrent.Executors

/**
 * The pictures of one document. ReadMD has no internet permission, so web
 * pictures are never fetched. A picture next to the document can only be read
 * after the reader has given access to the folder (Android's rule, not ours).
 */
class Images(context: Context, private val document: Uri?) {

    sealed class State {
        object Loading : State()
        object NeedsFolder : State()
        object Web : State()
        object Unavailable : State()

        /** width and height are the picture's own, before it was scaled down to save memory. */
        class Ready(val bitmap: Bitmap, val width: Int, val height: Int) : State()
    }

    /** Called on the main thread when a picture has finished loading. */
    var onLoaded: ((String) -> Unit)? = null

    private val resolver = context.applicationContext.contentResolver
    private val maxWidth = context.resources.displayMetrics.widthPixels
    private val states = HashMap<String, State>()
    private val worker = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private var bytesUsed = 0L  // worker thread only

    fun state(src: String): State {
        states[src]?.let { return it }
        val scheme = Uri.parse(src).scheme?.lowercase()
        val first = when {
            scheme == "http" || scheme == "https" -> State.Web
            scheme != null && scheme != "data" -> State.Unavailable
            else -> State.Loading
        }
        states[src] = first
        if (first == State.Loading && !worker.isShutdown) worker.execute {
            // Anything can be wrong with a picture or its provider.
            val result = runCatching { load(src) }.getOrDefault(State.Unavailable)
            main.post {
                states[src] = result
                onLoaded?.invoke(src)
            }
        }
        return first
    }

    /** Tries again, after the reader has given access to a folder. */
    fun retry() = states.values.removeAll { it == State.NeedsFolder }

    fun close() {
        onLoaded = null
        worker.shutdownNow()
    }

    private fun load(src: String): State {
        if (src.startsWith("data:", ignoreCase = true)) {
            val comma = src.indexOf(',')
            if (comma < 0 || !src.substring(0, comma).endsWith(";base64")) return State.Unavailable
            val bytes = Base64.decode(src.substring(comma + 1), Base64.DEFAULT)
            return decode(bytes)
        }
        val path = Uri.decode(src.substringBefore('#').substringBefore('?'))
        val source = document ?: return State.Unavailable
        if (path.isEmpty() || path.startsWith("/")) return State.Unavailable
        if (source.scheme == "file") {
            val folder = File(source.path!!).parentFile!!.canonicalFile
            val file = File(folder, path).canonicalFile
            if (!file.path.startsWith(folder.path + File.separator)) return State.Unavailable
            return decode(file.inputStream().use { read(it) })
        }
        var covered = false
        for (grant in resolver.persistedUriPermissions) {
            if (!DocumentsContract.isTreeUri(grant.uri)) continue
            val (inside, found) = find(grant.uri, source, path)
            covered = covered || inside
            if (found != null) return decode(resolver.openInputStream(found)!!.use { read(it) })
        }
        return if (covered) State.Unavailable else State.NeedsFolder
    }

    /** Looks for a file next to the document in a folder the reader has shared. */
    private fun find(tree: Uri, source: Uri, path: String): Pair<Boolean, Uri?> = runCatching {
        // On the phone's own storage, document ids are paths: "primary:Notes/a.md".
        if (source.authority == EXTERNAL_STORAGE && tree.authority == EXTERNAL_STORAGE) {
            val id = DocumentsContract.getDocumentId(source)
            val root = DocumentsContract.getTreeDocumentId(tree)
            val prefix = if (root.endsWith(":")) root else "$root/"
            if (!id.startsWith(prefix)) return false to null
            val volume = id.substringBefore(':')
            val parts = ArrayList(id.substringAfter(':').split('/').dropLast(1))
            for (part in path.split('/')) {
                when (part) {
                    "", "." -> {}
                    ".." -> if (parts.isEmpty()) return true to null else parts.removeAt(parts.size - 1)
                    else -> parts.add(part)
                }
            }
            val target = "$volume:${parts.joinToString("/")}"
            if (!target.startsWith(prefix)) return true to null
            val found = DocumentsContract.buildDocumentUriUsingTree(tree, target)
            return true to found.takeIf { runCatching { resolver.openInputStream(it)!!.close() }.isSuccess }
        }
        // Anything else ("Recent", "Downloads", other apps' providers) has ids that
        // say nothing about folders. The shared folder is the right one if it holds
        // a file with the document's name and size; then walk down by name.
        val self = nameAndSize(source) ?: return false to null
        var folder = DocumentsContract.getTreeDocumentId(tree)
        if (children(tree, folder)[self.first]?.second != self.second) return false to null
        for (part in path.split('/')) {
            if (part == "" || part == ".") continue
            folder = children(tree, folder)[part]?.first ?: return true to null
        }
        true to DocumentsContract.buildDocumentUriUsingTree(tree, folder)
    }.getOrDefault(false to null)

    private fun nameAndSize(file: Uri): Pair<String, Long>? {
        val columns = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        return resolver.query(file, columns, null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) to it.getLong(1) else null
        }
    }

    /** Name to document id and size. */
    private fun children(tree: Uri, folder: String): Map<String, Pair<String, Long>> {
        val list = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder)
        val columns = arrayOf(
            DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_SIZE,
        )
        val out = HashMap<String, Pair<String, Long>>()
        resolver.query(list, columns, null, null, null)?.use {
            while (it.moveToNext()) out[it.getString(0)] = it.getString(1) to it.getLong(2)
        }
        return out
    }

    private fun read(input: InputStream): ByteArray {
        val out = ByteArrayOutputStream()
        val chunk = ByteArray(64 * 1024)
        while (true) {
            val count = input.read(chunk)
            if (count < 0) return out.toByteArray()
            out.write(chunk, 0, count)
            check(out.size() <= MAX_FILE) { "picture file is too large" }
        }
    }

    private fun decode(bytes: ByteArray): State {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return State.Unavailable
        var sample = 1
        while (bounds.outWidth / sample > maxWidth ||
            bounds.outWidth.toLong() * bounds.outHeight / (sample * sample) > MAX_PIXELS
        ) sample *= 2
        val options = BitmapFactory.Options().apply { inSampleSize = sample }
        val bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options) ?: return State.Unavailable
        if (bytesUsed + bitmap.allocationByteCount > MAX_MEMORY) return State.Unavailable
        bytesUsed += bitmap.allocationByteCount
        return State.Ready(bitmap, bounds.outWidth, bounds.outHeight)
    }

    private companion object {
        const val EXTERNAL_STORAGE = "com.android.externalstorage.documents"
        const val MAX_FILE = 20 * 1024 * 1024
        const val MAX_PIXELS = 4_000_000L
        const val MAX_MEMORY = 64L * 1024 * 1024
    }
}
