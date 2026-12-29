package org.readmd.app

import android.app.Activity
import android.app.AlertDialog
import android.content.ClipData
import android.content.ClipboardManager
import android.content.ComponentName
import android.content.Intent
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import android.text.Editable
import android.text.InputType
import android.text.TextUtils
import android.text.TextWatcher
import android.text.format.DateUtils
import android.view.Gravity
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.PopupMenu
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.nio.charset.CharacterCodingException

/** The home page and the reader. */
class MainActivity : Activity() {

    private lateinit var prefs: Prefs
    private lateinit var design: Theme
    private var settings = ""

    private lateinit var home: LinearLayout
    private lateinit var recentList: LinearLayout
    private lateinit var reader: FrameLayout
    private lateinit var page: DocumentView
    private lateinit var readerBar: LinearLayout
    private lateinit var findBar: LinearLayout
    private lateinit var pageName: TextView
    private lateinit var findField: EditText
    private lateinit var findCount: TextView

    private var document: Document? = null
    private var uri: Uri? = null
    private var sharedText: String? = null
    private var openedFromHome = false
    private var loadNumber = 0  // drops results of a load the user has moved on from
    private var barShown = true
    private val handler = Handler(Looper.getMainLooper())
    private var stamp: String? = null  // the open file's date and size when it was read
    private var history = ArrayList<Pair<Uri, Int>>()  // pages left by following links
    private var waitingLink: String? = null  // to follow once its folder is shared
    private val watch = object : Runnable {
        override fun run() {
            reloadIfChanged()
            handler.postDelayed(this, WATCH_MILLIS)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        prefs = Prefs(this)
        design = Core.theme(prefs.isDark())
        applyTheme(design.dark)
        super.onCreate(savedInstanceState)
        settings = prefs.signature()
        if (prefs.keepScreenOn) window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        val root = FrameLayout(this)
        root.setBackgroundColor(color(Colors.BACKGROUND))
        root.addView(buildReader(), FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
        root.addView(buildHome(), FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))
        keepClearOfSystemBars(root)
        setContentView(root)

        openedFromHome = savedInstanceState?.getBoolean(KEY_FROM_HOME) ?: false
        val saved = savedInstanceState?.getString(KEY_URI)
        when {
            saved != null -> load(Uri.parse(saved), savedInstanceState.getInt(KEY_BLOCK))
            savedInstanceState?.getBoolean(KEY_HOME) == true -> showHome()
            intent.action == Intent.ACTION_VIEW || intent.action == Intent.ACTION_SEND -> open(intent)
            else -> showHome()
        }
        if (savedInstanceState == null) {
            // Both ask something, so neither interrupts a file being opened from elsewhere.
            if (home.visibility == View.VISIBLE && !Feedback.offerCrashReport(this)) DefaultApp.askOnce(this, prefs)
        }
    }

    override fun onResume() {
        super.onResume()
        // Settings changed: build the screen again with the new look.
        if (prefs.signature() != settings) recreate() else if (home.visibility == View.VISIBLE) listRecents()
        handler.post(watch)
    }

    override fun onPause() {
        super.onPause()
        handler.removeCallbacks(watch)
        rememberPlace()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putBoolean(KEY_HOME, home.visibility == View.VISIBLE)
        outState.putBoolean(KEY_FROM_HOME, openedFromHome)
        uri?.let {
            outState.putString(KEY_URI, it.toString())
            outState.putInt(KEY_BLOCK, page.topBlock)
        }
    }

    @Deprecated("Used because the replacement starts at Android 13")
    override fun onBackPressed() {
        when {
            findBar.visibility == View.VISIBLE -> closeFind()
            home.visibility != View.VISIBLE && history.isNotEmpty() -> goBack()
            home.visibility != View.VISIBLE && openedFromHome -> showHome()
            else -> {
                @Suppress("DEPRECATION")
                super.onBackPressed()
            }
        }
    }

    private fun color(index: Int) = design.colors[index]

    // Home

    private fun buildHome(): View {
        home = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(color(Colors.BACKGROUND))
        }
        val bar = bar(design)
        bar.addView(View(this), LinearLayout.LayoutParams(0, 0, 1f))
        bar.addView(iconButton(R.drawable.ic_settings, R.string.settings, color(Colors.TEXT)) { openSettings() })
        home.addView(bar)

        val open = label(getString(R.string.open_file), 16f, -1).apply {
            bold()
            gravity = Gravity.CENTER
            setPadding(dp(32), dp(12), dp(32), dp(12))
            background = GradientDrawable().apply {
                setColor(this@MainActivity.color(Colors.ACCENT))
                cornerRadius = dp(10).toFloat()
            }
            foreground = getDrawable(ripple(false))
            isFocusable = true
            setOnClickListener { pickFile() }
        }
        val logo = ImageView(this).apply {
            setImageResource(R.drawable.logo)
            contentDescription = getString(R.string.app_name)
        }
        val tagline = label(getString(R.string.tagline), 15f, color(Colors.MUTED)).apply {
            gravity = Gravity.CENTER
            setPadding(dp(24), dp(16), dp(24), 0)
        }

        recentList = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val column = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        column.addView(logo, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply {
            gravity = Gravity.CENTER_HORIZONTAL
            topMargin = dp(8)
        })
        column.addView(tagline, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        column.addView(open, LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT).apply {
            gravity = Gravity.CENTER_HORIZONTAL
            setMargins(0, dp(28), 0, dp(28))
        })
        column.addView(recentList, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        home.addView(ScrollView(this).apply { addView(column) }, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
        return home
    }

    private fun listRecents() {
        recentList.removeAllViews()
        val recents = prefs.recents()
        if (recents.isEmpty()) return
        recentList.addView(label(getString(R.string.recent), 14f, color(Colors.MUTED)).apply {
            setPadding(dp(20), dp(8), dp(20), dp(8))
        })
        for (recent in recents) {
            val row = LinearLayout(this).apply {
                gravity = Gravity.CENTER_VERTICAL
                minimumHeight = dp(56)
                setPadding(dp(20), dp(4), dp(20), dp(4))
                setBackgroundResource(ripple(false))
                setOnClickListener {
                    openedFromHome = true
                    history.clear()
                    load(recent.uri, prefs.place(recent.uri))
                }
                setOnLongClickListener { view ->
                    PopupMenu(this@MainActivity, view).apply {
                        menu.add(0, 1, 0, R.string.share)
                        menu.add(0, 2, 0, R.string.remove)
                        setOnMenuItemClickListener {
                            if (it.itemId == 1) {
                                shareFile(recent.uri, recent.name)
                            } else {
                                prefs.removeRecent(recent.uri)
                                listRecents()
                            }
                            true
                        }
                    }.show()
                    true
                }
            }
            row.addView(label(recent.name, 16f, color(Colors.TEXT)).apply {
                maxLines = 1
                ellipsize = TextUtils.TruncateAt.MIDDLE
            }, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
            val whenOpened = DateUtils.getRelativeTimeSpanString(
                recent.time, System.currentTimeMillis(), DateUtils.DAY_IN_MILLIS
            )
            row.addView(label(whenOpened, 13f, color(Colors.MUTED)).apply { setPadding(dp(12), 0, 0, 0) })
            recentList.addView(row, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        }
    }

    private fun showHome() {
        history.clear()
        stamp = null
        loadNumber++
        closeFind()
        rememberPlace()
        page.clearSelection()
        uri = null
        sharedText = null
        document = null
        page.show(Document(emptyList(), emptyList()))
        home.visibility = View.VISIBLE
        reader.visibility = View.GONE
        listRecents()
    }

    // Reader

    private fun buildReader(): View {
        reader = FrameLayout(this)
        page = DocumentView(this, design, prefs.font, prefs.textSize)
        page.onFirstText = { reportFullyDrawn() }  // logged with the time since start
        page.onTextSize = {
            prefs.textSize = it
            settings = prefs.signature()
        }
        page.onLink = ::follow
        page.onFolderNeeded = ::pickFolder
        page.onTap = { showBar(true) }
        page.onScrolled = { dy, y ->
            // The bar leaves while reading down and returns on the way up.
            if (findBar.visibility != View.VISIBLE) {
                if (dy > dp(4) && y > readerBar.height) showBar(false) else if (dy < -dp(4) || y <= 0) showBar(true)
            }
        }
        page.topInset = dp(56)
        reader.addView(page, FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT))

        val text = color(Colors.TEXT)
        readerBar = bar(design)
        readerBar.addView(iconButton(R.drawable.ic_back, R.string.back, text) {
            if (history.isNotEmpty()) goBack() else if (openedFromHome) showHome() else finish()
        })
        pageName = label("", 17f, text).apply {
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.MIDDLE
            setPadding(dp(8), 0, dp(8), 0)
        }
        readerBar.addView(pageName, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
        readerBar.addView(iconButton(R.drawable.ic_search, R.string.find, text) { openFind() })
        readerBar.addView(iconButton(R.drawable.ic_contents, R.string.contents, text) { showContents() })
        readerBar.addView(iconButton(R.drawable.ic_more, R.string.more, text) { showMenu(it) })
        reader.addView(readerBar, FrameLayout.LayoutParams(MATCH_PARENT, dp(56)))

        findBar = bar(design)
        findBar.visibility = View.GONE
        findBar.addView(iconButton(R.drawable.ic_close, R.string.close, text) { closeFind() })
        findField = EditText(this).apply {
            setHint(R.string.find_hint)
            setTextColor(text)
            setHintTextColor(color(Colors.MUTED))
            textSize = 16f
            background = null
            isSingleLine = true
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            imeOptions = EditorInfo.IME_ACTION_SEARCH or EditorInfo.IME_FLAG_NO_EXTRACT_UI
            addTextChangedListener(object : TextWatcher {
                override fun afterTextChanged(s: Editable) {
                    val count = page.find(s.toString())
                    findCount.text = if (s.isEmpty()) "" else "${page.matchNumber}/$count"
                }

                override fun beforeTextChanged(s: CharSequence, start: Int, count: Int, after: Int) {}
                override fun onTextChanged(s: CharSequence, start: Int, before: Int, count: Int) {}
            })
            setOnEditorActionListener { _, _, _ ->
                moveMatch(1)
                true
            }
        }
        findBar.addView(findField, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
        findCount = label("", 14f, color(Colors.MUTED))
        findBar.addView(findCount)
        findBar.addView(iconButton(R.drawable.ic_up, R.string.previous, text) { moveMatch(-1) })
        findBar.addView(iconButton(R.drawable.ic_down, R.string.next, text) { moveMatch(1) })
        reader.addView(findBar, FrameLayout.LayoutParams(MATCH_PARENT, dp(56)))
        return reader
    }

    private fun showBar(show: Boolean) {
        if (barShown == show) return
        barShown = show
        val target = if (show) 0f else -readerBar.height.toFloat()
        readerBar.animate().translationY(target).setDuration(150).start()
    }

    private fun openFind() {
        page.clearSelection()
        showBar(true)
        readerBar.visibility = View.INVISIBLE
        findBar.visibility = View.VISIBLE
        findField.requestFocus()
        getSystemService(InputMethodManager::class.java).showSoftInput(findField, 0)
    }

    private fun closeFind() {
        if (findBar.visibility != View.VISIBLE) return
        findField.setText("")
        findBar.visibility = View.GONE
        readerBar.visibility = View.VISIBLE
        getSystemService(InputMethodManager::class.java).hideSoftInputFromWindow(findField.windowToken, 0)
    }

    private fun moveMatch(step: Int) {
        val number = page.moveMatch(step)
        if (number > 0) findCount.text = findCount.text.toString().replaceBefore('/', number.toString())
    }

    private fun showContents() {
        val open = document ?: return
        val blocks = open.blocks
        val headings = blocks.indices.filter { blocks[it].kind == BlockKind.HEADING && !open.hidden(blocks[it]) }
        if (headings.isEmpty()) {
            Toast.makeText(this, R.string.no_headings, Toast.LENGTH_SHORT).show()
            return
        }
        // Sub-headings are indented under the highest level the page uses.
        val top = headings.minOf { blocks[it].level }
        val names = headings.map { "    ".repeat(blocks[it].level - top) + headingText(blocks[it]) }
        AlertDialog.Builder(this)
            .setTitle(R.string.contents)
            .setItems(names.toTypedArray()) { _, which -> page.scrollToBlock(headings[which]) }
            .show()
    }

    private fun showMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, R.string.open_menu)
            if (document != null) menu.add(0, 4, 0, R.string.share)
            if (document != null) menu.add(0, 3, 0, R.string.print_menu)
            menu.add(0, 2, 0, R.string.settings)
            setOnMenuItemClickListener {
                when (it.itemId) {
                    1 -> pickFile()
                    4 -> shareOpen()
                    3 -> Printing.start(this@MainActivity, prefs, document!!, pageName.text.toString(), if (sharedText == null) uri else null)
                    else -> openSettings()
                }
                true
            }
        }.show()
    }

    private fun follow(link: String) {
        if (link.startsWith("#")) {
            jump(link.drop(1))
            return
        }
        // Only web and mail links leave the app; anything else could name a private file.
        val target = Uri.parse(link)
        if (target.scheme?.lowercase() in listOf("http", "https", "mailto")) {
            runCatching { startActivity(Intent(Intent.ACTION_VIEW, target)) }
        }
        if (target.scheme == null) followFile(link)
    }

    private fun jump(anchor: String) {
        val wanted = anchor.lowercase()
        val blocks = document?.blocks ?: return
        val at = blocks.indexOfFirst { it.kind == BlockKind.HEADING && slug(headingText(it)) == wanted }
        if (at >= 0) page.scrollToBlock(at)
    }

    /** A link to another document beside this one. */
    private fun followFile(link: String) {
        val source = uri ?: return
        val path = Uri.decode(link.substringBefore('#').substringBefore('?'))
        if (path.substringAfterLast('.', "").lowercase() !in DOCUMENT_TYPES) return
        val anchor = link.substringAfter('#', "")
        val number = loadNumber
        Thread {
            val found = runCatching { Folders.sibling(contentResolver, source, path) }.getOrNull()
            runOnUiThread {
                if (isDestroyed || number != loadNumber) return@runOnUiThread
                val target = found?.uri
                if (target != null) {
                    history.add(source to page.topBlock)
                    rememberPlace()
                    load(target, 0, anchor)
                } else if (found?.needsFolder == true) {
                    waitingLink = link
                    Toast.makeText(this, R.string.link_folder, Toast.LENGTH_LONG).show()
                    pickFolder()
                } else {
                    Toast.makeText(this, R.string.cannot_open, Toast.LENGTH_SHORT).show()
                }
            }
        }.start()
    }

    private fun goBack() {
        val (source, block) = history.removeAt(history.size - 1)
        rememberPlace()
        load(source, block)
    }

    private fun headingText(block: Block) = block.text.replace("\uFFFC", "")

    /** For pictures that sit next to the document. */
    private fun pickFolder() {
        val pick = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
        uri?.let { pick.putExtra(DocumentsContract.EXTRA_INITIAL_URI, it) }
        startActivityForResult(pick, REQUEST_FOLDER)
    }

    /** As readmd::heading_slug in the core. */
    private fun slug(heading: String) = buildString {
        for (c in heading) {
            when {
                c in 'A'..'Z' -> append(c.lowercaseChar())
                c in 'a'..'z' || c in '0'..'9' || c == '-' || c == '_' || c.code >= 0x80 -> append(c)
                c == ' ' -> append('-')
            }
        }
    }

    fun copy(text: String) {
        // Android limits what can cross between apps at once.
        val clip = ClipData.newPlainText(getString(R.string.app_name), text.take(MAX_CLIP))
        getSystemService(ClipboardManager::class.java).setPrimaryClip(clip)
    }

    fun share(text: String) {
        val send = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text.take(MAX_CLIP))
        startActivity(Intent.createChooser(send, null))
    }

    /** The open document: the file itself, or the text another app sent. */
    private fun shareOpen() {
        val text = sharedText
        if (text != null) share(text) else uri?.let { shareFile(it, pageName.text.toString()) }
    }

    /** Sends the file, not its text, and lets the chosen app read that one file. */
    private fun shareFile(source: Uri, name: String) {
        runCatching {
            // A recent file may be gone by now; better to say so here than in the other app.
            contentResolver.query(source, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)!!.use {
                check(it.moveToFirst())
            }
            // As plain text: few apps accept the Markdown type.
            val send = Intent(Intent.ACTION_SEND)
                .setType("text/plain")
                .putExtra(Intent.EXTRA_STREAM, source)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            send.clipData = ClipData.newRawUri(name, source)
            val chooser = Intent.createChooser(send, null)
                .putExtra(Intent.EXTRA_EXCLUDE_COMPONENTS, arrayOf(ComponentName(this, MainActivity::class.java)))
            startActivity(chooser)
        }.onFailure {
            Toast.makeText(this, R.string.cannot_share, Toast.LENGTH_LONG).show()
        }
    }

    // Opening files

    private fun openSettings() = startActivity(Intent(this, SettingsActivity::class.java))

    /** "Open with" and "Share" from other apps. */
    private fun open(intent: Intent) {
        when (intent.action) {
            Intent.ACTION_VIEW -> {
                val data = intent.data
                history.clear()
                if (data != null) load(data, prefs.place(data)) else showHome()
            }
            Intent.ACTION_SEND -> {
                @Suppress("DEPRECATION")
                val stream = intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM)
                val text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT)?.toString()
                when {
                    stream != null -> load(stream, prefs.place(stream))
                    text != null -> {
                        sharedText = text
                        render(getString(R.string.app_name), 0) { text.toByteArray() }
                    }
                    else -> showHome()
                }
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
        val picked = data?.data
        if (resultCode != RESULT_OK || picked == null) return
        if (requestCode == REQUEST_FOLDER) {
            runCatching { contentResolver.takePersistableUriPermission(picked, Intent.FLAG_GRANT_READ_URI_PERMISSION) }
            page.reloadImages()
            waitingLink?.let {
                waitingLink = null
                followFile(it)
            }
        }
        if (requestCode != REQUEST_OPEN) return
        if (home.visibility == View.VISIBLE) openedFromHome = true
        rememberPlace()
        history.clear()
        load(picked, prefs.place(picked))
    }

    private fun load(source: Uri, startBlock: Int, anchor: String = "") {
        uri = source
        sharedText = null
        val name = nameOf(source)
        // Only files the app may open again later go in the recent list.
        val lasting = runCatching {
            contentResolver.takePersistableUriPermission(source, Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }.isSuccess
        render(name, startBlock, if (lasting) source else null, isPlain(name), anchor) { read(source) }
    }

    private fun nameOf(source: Uri): String = runCatching {
        contentResolver.query(source, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        }
    }.getOrNull() ?: source.lastPathSegment ?: getString(R.string.app_name)

    private class TooLarge : Exception()

    private fun isPlain(name: String) = name.substringAfterLast('.', "").lowercase() in PLAIN_TYPES

    /** Reads and parses off the main thread. */
    private fun render(
        name: String, startBlock: Int, recent: Uri? = null, plain: Boolean = false, anchor: String = "",
        bytes: () -> ByteArray,
    ) {
        closeFind()
        home.visibility = View.GONE
        reader.visibility = View.VISIBLE
        pageName.text = name
        showBar(true)
        stamp = null
        val source = if (sharedText == null) uri else null
        val number = ++loadNumber
        Thread {
            // Files come from other apps, so reading can fail in many ways.
            val read = source?.let { stampOf(it) }
            val result = runCatching { Core.document(bytes(), plain)!! }
            runOnUiThread {
                if (isDestroyed || number != loadNumber) return@runOnUiThread
                result.onSuccess {
                    document = it
                    stamp = read
                    page.show(it, startBlock, Images(this, source))
                    showBar(true)  // jumping to the saved place is not reading down
                    if (anchor.isNotEmpty()) page.post { jump(anchor) }
                    if (recent != null) prefs.addRecent(recent, name)
                }.onFailure {
                    val message = if (it is TooLarge) R.string.too_large else R.string.cannot_open
                    Toast.makeText(this, message, Toast.LENGTH_LONG).show()
                    if (recent != null) prefs.removeRecent(recent)
                    showHome()
                }
            }
        }.start()
    }

    /** Changes when the file is saved again; null if the provider will not say. */
    private fun stampOf(source: Uri): String? = runCatching {
        if (source.scheme == "file") File(source.path!!).let { return "${it.lastModified()} ${it.length()}" }
        contentResolver.query(source, null, null, null, null)?.use { row ->
            if (!row.moveToFirst()) return null
            listOf(DocumentsContract.Document.COLUMN_LAST_MODIFIED, OpenableColumns.SIZE).joinToString(" ") {
                val column = row.getColumnIndex(it)
                if (column < 0) "" else row.getString(column).orEmpty()
            }.takeIf { it.isNotBlank() }
        }
    }.getOrNull()

    private var checking = false

    /** Shows a saved change without losing the place. A file that cannot be read yet is left as it is. */
    private fun reloadIfChanged() {
        val source = uri ?: return
        val before = stamp ?: return
        if (checking || sharedText != null) return
        checking = true
        val number = loadNumber
        val plain = isPlain(pageName.text.toString())
        Thread {
            val now = stampOf(source)
            val changed = now?.takeIf { it != before }
                ?.let { runCatching { Core.document(read(source), plain) }.getOrNull() }
            runOnUiThread {
                checking = false
                if (isDestroyed || number != loadNumber || changed == null) return@runOnUiThread
                val top = page.topBlock
                stamp = now
                document = changed
                page.show(changed, top, Images(this, source))
                // Matches belonged to the old text.
                if (findBar.visibility == View.VISIBLE) findField.text = findField.text
            }
        }.start()
    }

    private fun rememberPlace() {
        val source = uri ?: return
        if (document != null) prefs.setPlace(source, page.topBlock)
    }

    private fun read(source: Uri): ByteArray {
        val input = contentResolver.openInputStream(source)!!
        val bytes = input.use {
            val out = ByteArrayOutputStream()
            val chunk = ByteArray(64 * 1024)
            while (true) {
                val count = it.read(chunk)
                if (count < 0) break
                out.write(chunk, 0, count)
                if (out.size() > MAX_BYTES) throw TooLarge()
            }
            out.toByteArray()
        }
        return toUtf8(bytes)
    }

    /** The core reads UTF-8 and marked UTF-16. Anything else is an older Western file, as on Windows. */
    private fun toUtf8(bytes: ByteArray): ByteArray {
        val first = bytes.getOrNull(0)?.toInt()?.and(0xFF)
        if (first == 0xFF || first == 0xFE) return bytes
        return try {
            Charsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes))
            bytes
        } catch (e: CharacterCodingException) {
            String(bytes, charset("windows-1252")).toByteArray()
        }
    }

    private companion object {
        const val REQUEST_OPEN = 1
        const val REQUEST_FOLDER = 2
        const val KEY_URI = "uri"
        const val KEY_BLOCK = "block"
        const val KEY_HOME = "home"
        const val KEY_FROM_HOME = "fromHome"
        const val MAX_BYTES = 10 * 1024 * 1024
        const val MAX_CLIP = 200_000
        const val WATCH_MILLIS = 1500L
        val PLAIN_TYPES = listOf("txt", "log")
        val DOCUMENT_TYPES = listOf("md", "markdown", "mdown", "mkd", "mkdn") + PLAIN_TYPES
    }
}
