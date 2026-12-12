package org.readmd.app

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowInsets
import android.widget.Button
import android.widget.FrameLayout
import android.widget.Toast
import java.io.ByteArrayOutputStream

/** One screen: the document, or a button to open one. */
class MainActivity : Activity() {

    private lateinit var document: DocumentView
    private lateinit var openButton: Button
    private var uri: Uri? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        document = DocumentView(this)
        document.visibility = View.GONE
        document.onFirstText = { reportFullyDrawn() }  // logged with the time since start
        openButton = Button(this).apply {
            setText(R.string.open_file)
            setOnClickListener { pickFile() }
        }
        val root = FrameLayout(this)
        root.addView(document, FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
        root.addView(openButton, FrameLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT, Gravity.CENTER))
        keepClearOfSystemBars(root)
        setContentView(root)

        val saved = savedInstanceState?.getString(KEY_URI)
        if (saved != null) {
            load(Uri.parse(saved), savedInstanceState.getInt(KEY_BLOCK))
        } else {
            open(intent)
        }
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        uri?.let {
            outState.putString(KEY_URI, it.toString())
            outState.putInt(KEY_BLOCK, document.topBlock)
        }
    }

    private fun keepClearOfSystemBars(root: View) {
        root.setOnApplyWindowInsetsListener { view, insets ->
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            } else {
                @Suppress("DEPRECATION")
                view.setPadding(
                    insets.systemWindowInsetLeft, insets.systemWindowInsetTop,
                    insets.systemWindowInsetRight, insets.systemWindowInsetBottom
                )
            }
            insets
        }
    }

    /** "Open with" and "Share" from other apps. */
    private fun open(intent: Intent) {
        when (intent.action) {
            Intent.ACTION_VIEW -> intent.data?.let { load(it) }
            Intent.ACTION_SEND -> {
                @Suppress("DEPRECATION")
                val stream = intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM)
                val text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT)
                if (stream != null) load(stream) else if (text != null) render(0) { text.toString() }
            }
        }
    }

    private fun pickFile() {
        val pick = Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE)
            .setType("*/*")  // many file providers do not know the Markdown type
        startActivityForResult(pick, REQUEST_OPEN)
    }

    @Deprecated("The replacement needs a support library")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode == REQUEST_OPEN && resultCode == RESULT_OK) data?.data?.let { load(it) }
    }

    private fun load(source: Uri, startBlock: Int = 0) {
        uri = source
        render(startBlock) { read(source) }
    }

    /** Reads and parses off the main thread. */
    private fun render(startBlock: Int, markdown: () -> String?) {
        openButton.visibility = View.GONE
        document.visibility = View.VISIBLE
        Thread {
            // Files come from other apps, so reading can fail in many ways.
            val blocks = runCatching { markdown()?.let(Core::blocks) }.getOrNull()
            runOnUiThread {
                if (isDestroyed) return@runOnUiThread
                if (blocks == null) {
                    document.visibility = View.GONE
                    openButton.visibility = View.VISIBLE
                    uri = null
                    Toast.makeText(this, R.string.cannot_open, Toast.LENGTH_LONG).show()
                } else {
                    document.show(blocks, startBlock)
                }
            }
        }.start()
    }

    /** Returns null for files too large to show. */
    private fun read(source: Uri): String? {
        val stream = contentResolver.openInputStream(source) ?: return null
        val bytes = stream.use { input ->
            val out = ByteArrayOutputStream()
            val chunk = ByteArray(64 * 1024)
            while (true) {
                val count = input.read(chunk)
                if (count < 0) break
                out.write(chunk, 0, count)
                if (out.size() > MAX_BYTES) return null
            }
            out.toByteArray()
        }
        return decode(bytes)
    }

    /** UTF-16 if it has a byte order mark, otherwise UTF-8; bad bytes become U+FFFD. */
    private fun decode(bytes: ByteArray): String {
        val first = bytes.getOrNull(0)?.toInt()?.and(0xFF)
        val second = bytes.getOrNull(1)?.toInt()?.and(0xFF)
        val utf16 = (first == 0xFF && second == 0xFE) || (first == 0xFE && second == 0xFF)
        return String(bytes, if (utf16) Charsets.UTF_16 else Charsets.UTF_8)
    }

    private companion object {
        const val REQUEST_OPEN = 1
        const val KEY_URI = "uri"
        const val KEY_BLOCK = "block"
        const val MAX_BYTES = 10 * 1024 * 1024
    }
}
