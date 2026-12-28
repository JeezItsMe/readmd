package org.readmd.app

import android.app.Activity
import android.app.AlertDialog
import android.app.Application
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputFilter
import android.text.InputType
import android.view.Gravity
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Crash reports, problem reports and feedback, as in the other ReadMD apps. The
 * user writes a comment, sees the details that go with it, and chooses how it
 * goes. Nothing leaves the phone unless they press a button. A report never
 * holds document text or file names.
 */
object Feedback {
    const val CRASH = "crash"
    const val PROBLEM = "problem"
    const val FEEDBACK = "feedback"
    private const val KEEP = 5

    private fun folder(context: Context) = File(context.filesDir, "crashes").apply { mkdirs() }

    /** Saved reports, oldest first: their names start with the time. */
    private fun saved(context: Context) =
        folder(context).listFiles { f -> f.name.startsWith("crash-") }.orEmpty().sortedBy { it.name }

    fun latest(context: Context): String? = saved(context).lastOrNull()?.readText()

    fun deleteAll(context: Context) = saved(context).forEach { it.delete() }

    fun about(context: Context): String {
        val version = context.packageManager.getPackageInfo(context.packageName, 0).versionName
        val dark = Prefs(context).isDark()
        return "ReadMD $version, ${Build.SUPPORTED_ABIS.firstOrNull()}\n" +
            "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})\n" +
            "${context.resources.displayMetrics.densityDpi} dpi, ${if (dark) "dark" else "light"} theme\n"
    }

    /** Catches crashes in Kotlin and in native code. */
    fun watch(context: Context) {
        val folder = folder(context)
        val about = about(context)
        Core.watchCrashes(folder.path, about)
        val before = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { thread, error ->
            runCatching {
                val report = StringBuilder(about)
                var cause: Throwable? = error
                // Class names and places only: a message can name a file.
                var depth = 0
                while (cause != null && depth++ < 4) {
                    report.append(if (depth == 1) "" else "Caused by ").append(cause.javaClass.name).append('\n')
                    cause.stackTrace.take(24).forEach { report.append("  ").append(it).append('\n') }
                    cause = cause.cause
                }
                File(folder, "crash-${System.currentTimeMillis()}.new.txt").writeText(report.take(4000).toString())
            }
            before?.uncaughtException(thread, error)
        }
    }

    /** On the start after a crash, shows the report. True if it did. */
    fun offerCrashReport(activity: Activity): Boolean {
        var all = saved(activity)
        all.dropLast(KEEP).forEach { it.delete() }
        all = all.takeLast(KEEP)
        var newest: File? = null
        for (file in all) {
            if (!file.name.endsWith(".new.txt")) continue
            // Marked as asked before asking.
            val seen = File(file.parentFile, file.name.removeSuffix(".new.txt") + ".txt")
            if (file.renameTo(seen)) newest = seen
        }
        if (newest == null) return false
        show(activity, CRASH)
        return true
    }

    fun show(context: Context, kind: String) =
        context.startActivity(Intent(context, ReportActivity::class.java).putExtra(ReportActivity.KIND, kind))
}

/** Starts the crash watch before anything else runs. */
class App : Application() {
    override fun onCreate() {
        super.onCreate()
        Feedback.watch(this)
    }
}

class ReportActivity : Activity() {

    private enum class Sent { YES, NO, UNKNOWN }  // unknown: it left, but no answer came back

    private lateinit var kind: String
    private lateinit var comment: EditText
    private lateinit var details: String
    private lateinit var send: Button
    private lateinit var others: List<Button>
    private var question = 0

    override fun onCreate(savedInstanceState: Bundle?) {
        val prefs = Prefs(this)
        val design = Core.theme(prefs.isDark())
        applyTheme(design.dark)
        super.onCreate(savedInstanceState)
        kind = intent.getStringExtra(KIND) ?: Feedback.FEEDBACK
        val text = design.colors[Colors.TEXT]
        val muted = design.colors[Colors.MUTED]

        val saved = if (kind == Feedback.FEEDBACK) null else Feedback.latest(this)
        details = saved ?: Feedback.about(this)
        val title: Int
        val intro: Int
        when (kind) {
            Feedback.CRASH -> {
                title = R.string.crash_title
                intro = R.string.crash_intro
                question = R.string.crash_question
            }
            Feedback.PROBLEM -> {
                title = R.string.problem_title
                intro = R.string.problem_intro
                question = R.string.problem_question
            }
            else -> {
                title = R.string.feedback_title
                intro = R.string.feedback_intro
                question = R.string.feedback_question
            }
        }

        val list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val bar = bar(design)
        bar.addView(iconButton(R.drawable.ic_back, R.string.back, text) { finish() })
        bar.addView(label(getString(title), 18f, text).apply { setPadding(dp(8), 0, 0, 0) })
        list.addView(bar)
        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(8), dp(20), dp(20))
        }
        list.addView(body)
        body.addView(label(getString(intro), 15f, text))
        body.addView(label(getString(question), 14f, muted).apply { setPadding(0, dp(16), 0, 0) })
        comment = EditText(this).apply {
            setTextColor(text)
            textSize = 16f
            minLines = 3
            gravity = Gravity.TOP
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE or
                InputType.TYPE_TEXT_FLAG_CAP_SENTENCES
            filters = arrayOf(InputFilter.LengthFilter(MAX_TYPED))
            id = android.R.id.edit  // kept over rotation
            contentDescription = getString(question)
        }
        body.addView(comment, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        body.addView(label(details, 12f, muted).apply {
            typeface = codeFont()
            setTextIsSelectable(true)
            setPadding(0, dp(12), 0, dp(12))
        })

        fun button(name: Int, action: () -> Unit) = Button(this).apply {
            setText(name)
            isAllCaps = false
            setOnClickListener { action() }
            body.addView(this, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        }
        send = button(R.string.send, ::send)
        val buttons = arrayListOf(button(R.string.open_email, ::email))
        var copy: Button? = null
        copy = button(R.string.copy) {
            val all = "To: $ADDRESS\nSubject: ${subject()}\n\n${whole()}"
            getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("ReadMD", all))
            copy?.setText(R.string.copied)
        }
        if (kind == Feedback.PROBLEM && saved != null) {
            buttons.add(button(R.string.delete_reports) {
                Feedback.deleteAll(this)
                finish()
            })
        }
        others = buttons
        button(if (kind == Feedback.CRASH) R.string.dont_send else R.string.close) { finish() }

        val root = ScrollView(this).apply {
            setBackgroundColor(design.colors[Colors.BACKGROUND])
            addView(list)
        }
        keepClearOfSystemBars(root)
        setContentView(root)
    }

    private fun subject(): String {
        val what = when (kind) {
            Feedback.CRASH -> "crash report"
            Feedback.PROBLEM -> "problem report"
            else -> "feedback"
        }
        return "ReadMD ${version()} $what"
    }

    private fun version() = packageManager.getPackageInfo(packageName, 0).versionName.orEmpty()

    /** What goes out: the question, the comment, then the details. */
    private fun whole() = "${getString(question)}\n${comment.text}\n\n$details"

    private fun email() {
        val to = Uri.parse("mailto:$ADDRESS?subject=${Uri.encode(subject())}&body=${Uri.encode(whole())}")
        runCatching { startActivity(Intent(Intent.ACTION_SENDTO, to)) }
            .onSuccess { finish() }
            .onFailure { tell(getString(R.string.no_email, ADDRESS)) }
    }

    private fun tell(message: String, done: Boolean = false) {
        if (isFinishing || isDestroyed) return
        AlertDialog.Builder(this)
            .setMessage(message)
            .setPositiveButton(android.R.string.ok) { _, _ -> if (done) finish() }
            .setOnCancelListener { if (done) finish() }
            .show()
    }

    private fun send() {
        // Feedback with nothing written would tell us nothing.
        if (kind == Feedback.FEEDBACK && comment.text.isBlank()) return tell(getString(R.string.write_first))
        setSending(true)
        val body = whole().toByteArray()
        val url = "$SERVER?kind=$kind&version=${version()}"
        val main = Handler(Looper.getMainLooper())
        Thread {
            val sent = post(url, body)
            main.post {
                setSending(false)
                when (sent) {
                    Sent.YES -> tell(getString(R.string.sent), done = true)
                    Sent.NO -> tell(getString(R.string.not_sent))
                    Sent.UNKNOWN -> tell(getString(R.string.maybe_sent))
                }
            }
        }.start()
    }

    private fun setSending(sending: Boolean) {
        send.setText(if (sending) R.string.sending else R.string.send)
        send.isEnabled = !sending
        for (button in others) button.isEnabled = !sending
    }

    private fun post(url: String, body: ByteArray): Sent {
        var left = false
        return runCatching {
            val connection = URL(url).openConnection() as HttpURLConnection
            try {
                connection.requestMethod = "POST"
                connection.instanceFollowRedirects = false
                connection.connectTimeout = 10_000
                connection.readTimeout = 30_000  // the server emails before it answers
                connection.doOutput = true
                connection.setFixedLengthStreamingMode(body.size)
                connection.setRequestProperty("Content-Type", "text/plain; charset=utf-8")
                connection.setRequestProperty("User-Agent", "ReadMD/${version()}")
                connection.outputStream.use { it.write(body) }
                left = true
                if (connection.responseCode == 200) Sent.YES else Sent.NO
            } finally {
                connection.disconnect()
            }
        }.getOrElse { if (left) Sent.UNKNOWN else Sent.NO }
    }

    companion object {
        const val KIND = "kind"
        private const val ADDRESS = "hello@readmd.org"
        private const val SERVER = "https://report.readmd.org/v1/report"  // server/report/worker.js
        private const val MAX_TYPED = 3000  // with the details it fits the server's limit
    }
}
