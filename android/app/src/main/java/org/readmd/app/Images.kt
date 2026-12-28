package org.readmd.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Base64
import java.io.ByteArrayOutputStream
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

    val loading get() = states.values.any { it == State.Loading }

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
        val found = Folders.sibling(resolver, source, path)
        val file = found.uri ?: return if (found.needsFolder) State.NeedsFolder else State.Unavailable
        return decode(resolver.openInputStream(file)!!.use { read(it) })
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
        const val MAX_FILE = 20 * 1024 * 1024
        const val MAX_PIXELS = 4_000_000L
        const val MAX_MEMORY = 64L * 1024 * 1024
    }
}
