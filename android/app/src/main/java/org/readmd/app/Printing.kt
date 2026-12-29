package org.readmd.app

import android.app.Activity
import android.app.AlertDialog
import android.content.res.Configuration
import android.graphics.Paint
import android.graphics.pdf.PdfDocument
import android.net.Uri
import android.os.Bundle
import android.os.CancellationSignal
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
import android.print.PageRange
import android.print.PrintAttributes
import android.print.PrintDocumentAdapter
import android.print.PrintDocumentInfo
import android.print.PrintManager
import android.widget.ArrayAdapter
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.Spinner
import android.widget.Switch
import java.io.FileOutputStream
import java.util.Locale

/**
 * Printing through Android's print service. ReadMD asks for the margins, page
 * numbers and paper size; Android's own screen starts on that paper and has the
 * printer, orientation, pages and copies, shows progress and has Cancel.
 */
object Printing {
    private val MARGINS = intArrayOf(10, 20, 30)  // millimetres
    private val PAPERS = arrayOf(  // in the order of R.array.papers
        PrintAttributes.MediaSize.ISO_A4, PrintAttributes.MediaSize.ISO_A5,
        PrintAttributes.MediaSize.NA_LETTER, PrintAttributes.MediaSize.NA_LEGAL,
    )

    fun start(activity: Activity, prefs: Prefs, document: Document, name: String, source: Uri?) {
        val layout = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(activity.dp(20), activity.dp(8), activity.dp(20), 0)
        }
        layout.addView(activity.label(activity.getString(R.string.margins), 14f, Core.theme(prefs.isDark()).colors[Colors.MUTED]))
        val group = RadioGroup(activity)
        activity.resources.getStringArray(R.array.margins).forEachIndexed { i, text ->
            group.addView(RadioButton(activity).apply {
                id = 1 + i
                this.text = text
            })
        }
        group.check(1 + MARGINS.indexOf(prefs.printMargin).coerceAtLeast(0))
        layout.addView(group)
        val numbers = Switch(activity).apply {
            setText(R.string.page_numbers)
            isChecked = prefs.pageNumbers
            minHeight = activity.dp(48)
        }
        layout.addView(numbers)
        layout.addView(activity.label(activity.getString(R.string.paper_size), 14f, Core.theme(prefs.isDark()).colors[Colors.MUTED]))
        val paper = Spinner(activity).apply {
            minimumHeight = activity.dp(48)
            adapter = ArrayAdapter.createFromResource(activity, R.array.papers, android.R.layout.simple_spinner_item).apply {
                setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item)
            }
        }
        // Until a size is chosen: Letter where it is the usual paper, else A4.
        val usual = if (Locale.getDefault().country in setOf("US", "CA")) PrintAttributes.MediaSize.NA_LETTER
            else PrintAttributes.MediaSize.ISO_A4
        val saved = PAPERS.indexOfFirst { it.id == prefs.paperSize }
        paper.setSelection(if (saved >= 0) saved else PAPERS.indexOf(usual))
        layout.addView(paper)
        AlertDialog.Builder(activity)
            .setTitle(R.string.page_setup)
            .setView(layout)
            .setNegativeButton(android.R.string.cancel, null)
            .setPositiveButton(R.string.print) { _, _ ->
                prefs.printMargin = MARGINS[(group.checkedRadioButtonId - 1).coerceIn(0, MARGINS.size - 1)]
                prefs.pageNumbers = numbers.isChecked
                val size = PAPERS[paper.selectedItemPosition.coerceIn(0, PAPERS.size - 1)]
                prefs.paperSize = size.id
                val attributes = PrintAttributes.Builder().setMediaSize(size).build()
                val adapter = Pages(activity, prefs.font, document.unfolded(), name, source, prefs.printMargin, prefs.pageNumbers)
                runCatching { activity.getSystemService(PrintManager::class.java).print(name, adapter, attributes) }
            }
            .show()
    }

    private class Pages(
        activity: Activity, font: Int, private val document: Document, private val name: String, source: Uri?,
        private val marginMm: Int, private val numbers: Boolean,
    ) : PrintDocumentAdapter() {
        private val main = Handler(Looper.getMainLooper())
        private val theme = Core.theme(false)  // paper is white
        private val view: DocumentView
        private val images: Images
        private var breaks = listOf(0, 0)
        private var width = 0  // of the paper, in points
        private var height = 0
        private var margin = 0f

        init {
            // One unit of the design is 1/96 inch on paper, as on Windows, whatever the screen.
            val flat = Configuration(activity.resources.configuration).apply {
                densityDpi = 160
                fontScale = 1f
            }
            val context = activity.createConfigurationContext(flat)
            view = DocumentView(context, theme, font, theme.sizes[Sizes.BODY].toInt(), paper = true)
            images = Images(context, source)
            view.show(document, 0, images)
            for (block in document.blocks) {
                for (span in block.spans) {
                    if (span.flags and Span.IMAGE != 0) document.links.getOrNull(span.image)?.let { images.state(it) }
                }
            }
        }

        override fun onLayout(
            old: PrintAttributes?, new: PrintAttributes, cancel: CancellationSignal,
            callback: LayoutResultCallback, extras: Bundle?,
        ) {
            val media = new.mediaSize ?: return callback.onLayoutFailed(null)
            width = media.widthMils * 72 / 1000
            height = media.heightMils * 72 / 1000
            margin = marginMm * 72 / 25.4f
            val room = height - 2 * margin - if (numbers) NUMBER_ROOM else 0f
            var started = false
            fun step() {
                if (cancel.isCanceled) return callback.onLayoutCancelled()
                runCatching {
                    // Pictures first: their sizes decide where the pages break.
                    if (images.loading) return@runCatching false
                    if (!started) {
                        view.startPaper(((width - 2 * margin) / SCALE).toInt(), (room / SCALE).toInt())
                        started = true
                    }
                    view.placeSome(SLICE_MILLIS)
                }.onFailure {
                    callback.onLayoutFailed(null)
                }.onSuccess { done ->
                    if (!done) {
                        main.postDelayed(::step, 10)
                        return
                    }
                    breaks = view.pageBreaks()
                    val info = PrintDocumentInfo.Builder(name)
                        .setContentType(PrintDocumentInfo.CONTENT_TYPE_DOCUMENT)
                        .setPageCount(breaks.size - 1)
                        .build()
                    callback.onLayoutFinished(info, true)
                }
            }
            step()
        }

        override fun onWrite(
            pages: Array<PageRange>, destination: ParcelFileDescriptor, cancel: CancellationSignal,
            callback: WriteResultCallback,
        ) {
            val wanted = (0 until breaks.size - 1).filter { page -> pages.any { page >= it.start && page <= it.end } }
            val pdf = PdfDocument()
            val numberPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
                color = theme.colors[Colors.MUTED]
                textSize = 9f
                textAlign = Paint.Align.RIGHT
            }
            var at = 0
            fun fail() {
                pdf.close()
                destination.close()
                callback.onWriteFailed(null)
            }
            // A page at a time, so that Cancel is heard.
            fun step() {
                if (cancel.isCanceled) {
                    pdf.close()
                    destination.close()
                    return callback.onWriteCancelled()
                }
                if (at < wanted.size) {
                    val number = wanted[at++]
                    runCatching {
                        val page = pdf.startPage(PdfDocument.PageInfo.Builder(width, height, number + 1).create())
                        val canvas = page.canvas
                        canvas.save()
                        canvas.translate(margin, margin)
                        canvas.scale(SCALE, SCALE)
                        view.drawPage(canvas, breaks[number], breaks[number + 1])
                        canvas.restore()
                        if (numbers) canvas.drawText("${number + 1}", width - margin, height - margin, numberPaint)
                        pdf.finishPage(page)
                    }.onFailure { return fail() }
                    main.post(::step)
                    return
                }
                Thread {
                    val written = runCatching { FileOutputStream(destination.fileDescriptor).use { pdf.writeTo(it) } }
                    main.post {
                        if (written.isFailure) return@post fail()
                        pdf.close()
                        destination.close()
                        callback.onWriteFinished(pages)
                    }
                }.start()
            }
            step()
        }

        override fun onFinish() = images.close()

        private companion object {
            const val SCALE = 0.75f  // points (1/72 inch) for each 1/96 inch
            const val NUMBER_ROOM = 18f
            const val SLICE_MILLIS = 12
        }
    }
}
