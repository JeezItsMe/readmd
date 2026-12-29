package org.readmd.app

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Build
import android.os.SystemClock
import android.text.Layout
import android.text.SpannableString
import android.text.Spanned
import android.text.StaticLayout
import android.text.TextDirectionHeuristics
import android.text.TextPaint
import android.text.style.BackgroundColorSpan
import android.text.style.ForegroundColorSpan
import android.text.style.RelativeSizeSpan
import android.text.style.StrikethroughSpan
import android.text.style.StyleSpan
import android.text.style.SubscriptSpan
import android.text.style.SuperscriptSpan
import android.text.style.TabStopSpan
import android.text.style.UnderlineSpan
import android.text.style.MetricAffectingSpan
import android.util.TypedValue
import android.view.ActionMode
import android.view.GestureDetector
import android.view.HapticFeedbackConstants
import android.view.Menu
import android.view.MenuItem
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import android.widget.EdgeEffect
import android.widget.OverScroller
import java.text.BreakIterator
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.roundToInt

/**
 * Draws a document with Android's own text engine, scrolls it, and handles
 * selection and find highlights.
 *
 * Only the first two screens are laid out before drawing; the rest follows in
 * short slices between frames. Only visible blocks are drawn.
 */
class DocumentView(
    context: Context, private val theme: Theme, private val font: Int, private var textSize: Int,
    /** Laid out for printing: nothing scrolls sideways. */
    private val paper: Boolean = false,
) :
    View(context, null, android.R.attr.scrollViewStyle) {

    /** One run of text: a paragraph, a code block or a table cell. */
    private class Piece(val layout: StaticLayout, val start: Int, val x: Int, val y: Int)

    private class Placed(
        val block: Block, val pieces: List<Piece>, var top: Int, val height: Int,
        /** The part of the screen the block may draw in, and how far it scrolls sideways. */
        val left: Int, val right: Int, val overflow: Int, val sidewaysKey: Int,
        val columns: IntArray? = null,
    ) {
        val bottom get() = top + height
    }

    /** A character position: block index and offset in that block's text. */
    private data class Spot(val block: Int, val offset: Int) : Comparable<Spot> {
        override fun compareTo(other: Spot) =
            if (block != other.block) block.compareTo(other.block) else offset.compareTo(other.offset)
    }

    private class Match(val block: Int, val start: Int, val end: Int)

    /** Called once after the first frame that shows document text. */
    var onFirstText: (() -> Unit)? = null
    var onTap: (() -> Unit)? = null
    var onLink: ((String) -> Unit)? = null
    var onScrolled: ((dy: Int, y: Int) -> Unit)? = null
    var onTextSize: ((Int) -> Unit)? = null

    /** Room above the text for the bar that floats over it. */
    var topInset = 0
        set(value) {
            if (field != value) {
                field = value
                relayoutKeepingPlace()
            }
        }

    private var document = Document(emptyList(), emptyList())
    private val blocks get() = document.blocks
    private val placed = ArrayList<Placed>()
    private var nextTop = 0
    private var columnLeft = 0
    private var columnWidth = 0
    private var pendingBlock = -1  // block to scroll to once there is a width

    private var anchor: Spot? = null
    private var focus: Spot? = null
    private var actionMode: ActionMode? = null
    private var draggingHandle = false
    private var dragX = 0f
    private var dragY = 0f

    private var matches: List<Match> = emptyList()
    private var currentMatch = 0
    private var query = ""

    /** Called when the reader taps a picture that needs access to its folder. */
    var onFolderNeeded: (() -> Unit)? = null
    private var images: Images? = null
    private val arrived = HashSet<String>()  // pictures loaded since the last layout

    private val tableColumns = HashMap<Table, IntArray>()
    private val sideways = HashMap<Int, Int>()  // how far each wide block is scrolled
    private var dragSideways: Int? = null  // block being dragged sideways
    private var dragDecided = false
    private var flingSideways = -1
    private val sidewaysScroller = OverScroller(context)

    private val scroller = OverScroller(context)
    private val topEdge = EdgeEffect(context)
    private val bottomEdge = EdgeEffect(context)

    private fun color(index: Int) = theme.colors[index]
    private val selectionPaint = Paint().apply { color = color(Colors.SELECTION) }
    private val findPaint = Paint().apply { color = color(Colors.FIND) }
    private val currentFindPaint = Paint().apply { color = color(Colors.FIND_CURRENT) }
    private val codeBackground = Paint().apply { color = color(Colors.CODE_BACKGROUND) }
    private val rule = Paint().apply { color = color(Colors.RULE) }
    private val handlePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = color(Colors.ACCENT) }
    private val tableHeadBackground = Paint().apply { color = color(Colors.TABLE_HEAD) }
    private val zebraBackground = Paint().apply { color = color(Colors.ZEBRA) }
    private val scrollThumb = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = color(Colors.MUTED)
        alpha = 110
    }

    private lateinit var body: TextPaint
    private lateinit var code: TextPaint
    private lateinit var headerCell: TextPaint
    private lateinit var headings: List<TextPaint>

    private val gestures = GestureDetector(context, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDown(e: MotionEvent): Boolean {
            scroller.forceFinished(true)
            sidewaysScroller.forceFinished(true)
            dragSideways = null
            dragDecided = false
            return true
        }

        override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distanceX: Float, distanceY: Float): Boolean {
            // The first movement decides: along a wide block, or up and down the page.
            if (!dragDecided) {
                dragDecided = true
                if (e1 != null && abs(distanceX) > abs(distanceY)) dragSideways = wideBlockAt(e1.y)
            }
            dragSideways?.let {
                scrollSideways(it, distanceX.roundToInt())
                return true
            }
            val wanted = scrollY + distanceY.toInt()
            if (wanted < 0) {
                topEdge.onPull(-distanceY / height)
                postInvalidateOnAnimation()
            } else if (wanted > maxScroll()) {
                bottomEdge.onPull(distanceY / height)
                postInvalidateOnAnimation()
            }
            scrollTo(0, wanted.coerceIn(0, maxScroll()))
            awakenScrollBars()
            return true
        }

        override fun onFling(e1: MotionEvent?, e2: MotionEvent, velocityX: Float, velocityY: Float): Boolean {
            val wide = dragSideways
            if (wide != null) {
                val item = placed.getOrNull(wide) ?: return true
                flingSideways = wide
                sidewaysScroller.fling(offset(item), 0, -velocityX.toInt(), 0, 0, item.overflow, 0, 0)
                postInvalidateOnAnimation()
                return true
            }
            scroller.fling(0, scrollY, 0, -velocityY.toInt(), 0, 0, 0, maxScroll())
            postInvalidateOnAnimation()
            return true
        }

        override fun onSingleTapUp(e: MotionEvent): Boolean {
            if (anchor != null) {
                clearSelection()
                return true
            }
            tap(e.x, e.y)
            return true
        }

        override fun onLongPress(e: MotionEvent) = selectWord(e.x, e.y)
    })

    private val pinch = ScaleGestureDetector(context, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
        private var scale = 1f
        private var startSize = 0

        override fun onScaleBegin(detector: ScaleGestureDetector): Boolean {
            scale = 1f
            startSize = textSize
            return true
        }

        override fun onScale(detector: ScaleGestureDetector): Boolean {
            scale *= detector.scaleFactor
            val size = (startSize * scale).roundToInt().coerceIn(Prefs.MIN_TEXT_SIZE, Prefs.MAX_TEXT_SIZE)
            if (size != textSize) setTextSize(size)
            return true
        }
    })

    private val layoutSlice = object : Runnable {
        override fun run() {
            val deadline = SystemClock.uptimeMillis() + 6
            while (placed.size < blocks.size && SystemClock.uptimeMillis() < deadline) placeNext()
            awakenScrollBars()
            if (placed.size < blocks.size) postOnAnimation(this)
        }
    }

    // Keeps scrolling while a selection handle is held near the top or bottom.
    private val autoScroll = object : Runnable {
        override fun run() {
            if (!draggingHandle) return
            val edge = dp(64f)
            val step = when {
                dragY < topInset + edge -> -dp(12f)
                dragY > height - edge -> dp(12f)
                else -> 0
            }
            if (step != 0) scrollTo(0, (scrollY + step).coerceIn(0, maxScroll()))
            // And sideways in a wide block.
            val spot = focus
            val item = spot?.let { placed.getOrNull(it.block) }
            var across = 0
            if (item != null && item.overflow > 0) {
                if (dragX < item.left + edge / 2) across = -dp(8f) else if (dragX > item.right - edge / 2) across = dp(8f)
                if (across != 0) scrollSideways(spot.block, across)
            }
            if (step != 0 || across != 0) moveFocus(dragX, dragY)
            postOnAnimation(this)
        }
    }

    init {
        isVerticalScrollBarEnabled = true
        setWillNotDraw(false)
        setBackgroundColor(color(Colors.BACKGROUND))
        makePaints()
    }

    /** Index of the block at the top of the screen, to restore the position later. */
    val topBlock: Int
        get() = if (placed.isEmpty()) pendingBlock.coerceAtLeast(0) else firstVisible()

    fun show(newDocument: Document, startBlock: Int = 0, newImages: Images? = null) {
        clearSelection()
        matches = emptyList()
        images?.close()
        images = newImages
        newImages?.onLoaded = ::pictureArrived
        arrived.clear()
        sideways.clear()
        document = newDocument
        pendingBlock = startBlock
        relayout()
    }

    fun setTextSize(size: Int) {
        textSize = size
        makePaints()
        onTextSize?.invoke(size)
        relayoutKeepingPlace()
    }

    private fun dp(value: Float) = (value * resources.displayMetrics.density).toInt()

    private fun size(index: Int) = dp(theme.sizes[index])

    private fun makePaints() {
        val face = when (font) {
            Prefs.FONT_SERIF -> Typeface.SERIF
            Prefs.FONT_MONO -> context.codeFont()
            else -> context.textFont()
        }
        val scale = textSize / theme.sizes[Sizes.BODY]
        fun paint(size: Float, typeface: Typeface) = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
            // sp, so the system's font size setting applies too.
            textSize = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, size * scale, resources.displayMetrics)
            this.typeface = typeface
            color = color(Colors.TEXT)
        }
        body = paint(theme.sizes[Sizes.BODY], face)
        code = paint(theme.sizes[Sizes.CODE], context.codeFont())
        headerCell = paint(theme.sizes[Sizes.BODY], Typeface.create(face, Typeface.BOLD))
        headings = List(6) { paint(theme.sizes[Sizes.HEADING_1 + it], Typeface.create(face, Typeface.BOLD)) }
    }

    private fun relayoutKeepingPlace() {
        if (placed.isNotEmpty()) pendingBlock = firstVisible()
        relayout()
    }

    private fun relayout() {
        removeCallbacks(layoutSlice)
        scroller.forceFinished(true)
        sidewaysScroller.forceFinished(true)
        placed.clear()
        tableColumns.clear()
        nextTop = topInset + size(Sizes.PAGE_MARGIN)
        scrollTo(0, 0)
        invalidate()
        if (width == 0 || blocks.isEmpty()) return

        columnWidth = minOf(width - 2 * size(Sizes.PAGE_MARGIN), size(Sizes.MAX_WIDTH)).coerceAtLeast(1)
        columnLeft = (width - columnWidth) / 2

        val target = pendingBlock.coerceIn(0, blocks.size - 1)
        ensurePlaced(target)
        val targetTop = if (target == 0) 0 else placed[target].top - topInset
        while (placed.size < blocks.size && nextTop < targetTop + 2 * height) placeNext()
        pendingBlock = -1
        scrollTo(0, targetTop.coerceIn(0, maxScroll()))
        if (placed.size < blocks.size) postOnAnimation(layoutSlice)
    }

    private fun ensurePlaced(index: Int) {
        while (placed.size <= index && placed.size < blocks.size) placeNext()
    }

    private fun placeNext() {
        val index = placed.size
        val item = place(index, nextTop)
        placed.add(item)
        nextTop = item.bottom + gapAfter(index)
    }

    /** Rows of one table touch each other; everything else has a gap. */
    private fun gapAfter(index: Int): Int {
        if (document.hidden(blocks[index]) || blocks[index].continues) return 0
        val table = blocks[index].row?.table ?: return size(Sizes.BLOCK_GAP)
        return if (blocks.getOrNull(index + 1)?.row?.table === table) 0 else size(Sizes.BLOCK_GAP)
    }

    private fun place(index: Int, top: Int): Placed {
        val block = blocks[index]
        if (document.hidden(block)) return Placed(block, emptyList(), top, 0, 0, 0, 0, index)
        val indent = block.quoteDepth * size(Sizes.QUOTE_INDENT) +
            (block.listDepth - 1).coerceAtLeast(0) * size(Sizes.LIST_INDENT)
        val width = (columnWidth - indent).coerceAtLeast(1)
        val left = columnLeft + indent
        val right = left + width
        return when (block.kind) {
            BlockKind.RULE -> Placed(block, emptyList(), top, dp(1f), left, right, 0, index)
            BlockKind.CODE -> if (document.plain) {
                // A text file: its own lines, wrapped, with no box.
                val layout = textLayout(tabbed(block.text), code, width)
                Placed(block, listOf(Piece(layout, 0, left, 0)), top, layout.height, left, right, 0, index)
            } else {
                val padding = size(Sizes.CODE_PADDING)
                val inner = (width - 2 * padding).coerceAtLeast(1)
                val text = tabbed(styled(block, 0, block.text.length, code, inner))
                // Code keeps its own lines; a long one scrolls sideways.
                val lines = if (paper) inner else ceil(Layout.getDesiredWidth(text, code)).toInt() + dp(1f)
                val layout = textLayout(text, code, maxOf(inner, lines))
                Placed(
                    block, listOf(Piece(layout, 0, left + padding, padding)), top, layout.height + 2 * padding,
                    left, right, (lines - inner).coerceAtLeast(0), index,
                )
            }
            BlockKind.TABLE -> placeRow(index, top, left, width)
            else -> {
                val paint = if (block.kind == BlockKind.HEADING) headings[(block.level - 1).coerceIn(0, 5)] else body
                val layout = textLayout(styled(block, 0, block.text.length, paint, width), paint, width)
                Placed(block, listOf(Piece(layout, 0, left, 0)), top, layout.height, left, right, 0, index)
            }
        }
    }

    private fun cellPaint(row: Row) = if (row.header) headerCell else body

    private fun placeRow(index: Int, top: Int, left: Int, width: Int): Placed {
        val block = blocks[index]
        val row = block.row!!
        val padX = size(Sizes.CELL_PADDING_X)
        val padY = size(Sizes.CELL_PADDING_Y)
        val widths = tableColumns.getOrPut(row.table) { measureTable(index - row.number, width) }
        val pieces = ArrayList<Piece>(widths.size)
        var x = left
        var height = 0
        for (c in widths.indices) {
            val paint = cellPaint(row)
            val text = styled(block, row.starts[c], row.ends[c], paint, widths[c])
            val alignment = when (row.table.align[c]) {
                2 -> Layout.Alignment.ALIGN_CENTER
                3 -> Layout.Alignment.ALIGN_OPPOSITE
                else -> Layout.Alignment.ALIGN_NORMAL
            }
            val layout = textLayout(text, paint, widths[c], alignment)
            pieces.add(Piece(layout, row.starts[c], x + padX, padY))
            height = maxOf(height, layout.height)
            x += widths[c] + 2 * padX
        }
        val first = index - row.number
        return Placed(
            block, pieces, top, height + 2 * padY, left, left + width, (x - left - width).coerceAtLeast(0), first, widths,
        )
    }

    /** Column widths from the first rows; very long tables are not measured to the end. */
    private fun measureTable(first: Int, width: Int): IntArray {
        val table = blocks[first].row!!.table
        val cells = ArrayList<List<CharSequence>>()
        val paints = ArrayList<TextPaint>()
        var i = first
        while (cells.size < MEASURED_ROWS && blocks.getOrNull(i)?.row?.table === table) {
            val block = blocks[i++]
            val row = block.row!!
            val paint = cellPaint(row)
            cells.add(List(row.starts.size) { styled(block, row.starts[it], row.ends[it], paint, width * 2 / 3) })
            paints.add(paint)
        }
        val available = width - table.align.size * 2 * size(Sizes.CELL_PADDING_X) - dp(1f)
        return columnWidths(cells, paints, available, dp(READABLE_COLUMN), width * 2 / 3, paper)
    }

    /** The block's text from `from` to `to` with its styles and pictures. */
    private fun styled(block: Block, from: Int, to: Int, paint: TextPaint, maxWidth: Int): CharSequence {
        val whole = from == 0 && to == block.text.length
        val plain = if (whole) block.text else block.text.substring(from, to)
        if (block.spans.isEmpty()) return plain
        val text = SpannableString(plain)
        var i = 0
        while (i < block.spans.size) {
            val span = block.spans[i++]
            val start = (span.start - from).coerceIn(0, text.length)
            var end = (span.end - from).coerceIn(start, text.length)
            if (span.start < from || span.start >= to) continue
            fun add(what: Any, until: Int = end) = text.setSpan(what, start, until, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            val bold = span.flags and Span.BOLD != 0
            val italic = span.flags and Span.ITALIC != 0
            if (bold || italic) {
                add(StyleSpan(if (bold && italic) Typeface.BOLD_ITALIC else if (bold) Typeface.BOLD else Typeface.ITALIC))
            }
            if (span.flags and Span.STRIKE != 0) add(StrikethroughSpan())
            if (span.flags and Span.CODE != 0 && block.kind != BlockKind.CODE) {
                add(FontSpan(context.codeFont()))
                add(BackgroundColorSpan(color(Colors.INLINE_CODE_BACKGROUND)))
            }
            if (span.flags and Span.LINK != 0 || block.foldHead > 0) add(ForegroundColorSpan(color(Colors.LINK)))
            if (span.flags and Span.UNDERLINE != 0) add(UnderlineSpan())
            if (span.flags and Span.HIGHLIGHT != 0) add(BackgroundColorSpan(color(Colors.MARK)))
            if (span.flags and Span.SUBSCRIPT != 0) {
                add(SubscriptSpan())
                add(RelativeSizeSpan(0.72f))
            }
            syntaxColor(span.flags)?.let { add(ForegroundColorSpan(color(it))) }
            if (span.flags and Span.SUPERSCRIPT != 0) {
                add(SuperscriptSpan())
                add(RelativeSizeSpan(0.72f))
            }
            if (span.flags and Span.IMAGE != 0) {
                // Styled alt text arrives as several spans of the same picture.
                var last = span.end
                while (i < block.spans.size && block.spans[i].image == span.image && block.spans[i].start == last) {
                    last = block.spans[i++].end
                }
                end = (last - from).coerceIn(start, text.length)
                if (end > start) add(picture(span.image, plain.substring(start, end), paint, maxWidth), end)
            }
        }
        return text
    }

    private fun syntaxColor(flags: Int) = when {
        flags and Span.SYNTAX_KEYWORD != 0 -> Colors.SYNTAX_KEYWORD
        flags and Span.SYNTAX_STRING != 0 -> Colors.SYNTAX_STRING
        flags and Span.SYNTAX_COMMENT != 0 -> Colors.SYNTAX_COMMENT
        flags and Span.SYNTAX_NUMBER != 0 -> Colors.SYNTAX_NUMBER
        else -> null
    }

    /** Tab stops every four characters of the code font. */
    private fun tabbed(text: CharSequence): CharSequence {
        if (!text.contains('\t')) return text
        val step = ceil(code.measureText("    ")).toInt().coerceAtLeast(1)
        val out = SpannableString(text)
        for (i in 1..MAX_TABS) out.setSpan(TabStopSpan.Standard(i * step), 0, out.length, Spanned.SPAN_INCLUSIVE_INCLUSIVE)
        return out
    }

    /** What stands where a picture is: the picture, or a few words about it. */
    private fun picture(link: Int, alt: String, paint: TextPaint, maxWidth: Int): Any {
        val source = document.links.getOrNull(link).orEmpty()
        val state = images?.state(source) ?: Images.State.Unavailable
        if (state is Images.State.Ready) {
            // A picture's pixels count as dp, shrunk to fit the space.
            var width = dp(state.width.toFloat()).coerceAtLeast(1)
            var height = dp(state.height.toFloat()).coerceAtLeast(1)
            if (width > maxWidth) {
                height = (height.toLong() * maxWidth / width).toInt().coerceAtLeast(1)
                width = maxWidth
            }
            if (paper && height > paperHeight) {
                width = (width.toLong() * paperHeight / height).toInt().coerceAtLeast(1)
                height = paperHeight
            }
            return PictureSpan(state.bitmap, width, height, theme.sizes[Sizes.LINE_SPACING])
        }
        val name = if (alt != "￼" && alt.isNotBlank()) alt else context.getString(R.string.picture)
        val label = when (state) {
            Images.State.NeedsFolder -> context.getString(R.string.picture_tap, name)
            else -> "[$name]"
        }
        val tint = if (state == Images.State.NeedsFolder || state == Images.State.Web) Colors.LINK else Colors.MUTED
        return PictureLabelSpan(label, color(tint), maxWidth)
    }

    // Lint wants LineBreaker's constant, which needs Android 10. Layout's has
    // the same value and works back to the oldest Android we support.
    @SuppressLint("WrongConstant")
    private fun textLayout(
        text: CharSequence, paint: TextPaint, width: Int, alignment: Layout.Alignment = Layout.Alignment.ALIGN_NORMAL,
    ): StaticLayout {
        val builder = StaticLayout.Builder.obtain(text, 0, text.length, paint, width.coerceAtLeast(1))
            .setAlignment(alignment)
            .setTextDirection(TextDirectionHeuristics.FIRSTSTRONG_LTR)
            .setLineSpacing(0f, theme.sizes[Sizes.LINE_SPACING])
            .setBreakStrategy(Layout.BREAK_STRATEGY_HIGH_QUALITY)
        // Tall scripts such as Bangla need the line height of the font actually used.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) builder.setUseLineSpacingFromFallbacks(true)
        return builder.build()
    }

    /** Redoes the blocks that show a picture once it has loaded, keeping the page still. */
    private fun pictureArrived(source: String) {
        if (arrived.isEmpty()) post { replaceArrived() }
        arrived.add(source)
    }

    private fun replaceArrived() {
        val sources = HashSet(arrived)
        arrived.clear()
        if (placed.isEmpty()) return
        fun shows(block: Block) = block.spans.any {
            it.flags and Span.IMAGE != 0 && document.links.getOrNull(it.image) in sources
        }
        val tables = HashSet<Table>()
        for (i in placed.indices) if (shows(blocks[i])) blocks[i].row?.let { tables.add(it.table) }
        for (table in tables) tableColumns.remove(table)

        val anchorBlock = firstVisible()
        val fromTop = placed[anchorBlock].top - scrollY
        var changed = false
        var top = 0
        for (i in placed.indices) {
            val item = placed[i]
            if (shows(item.block) || item.block.row?.table in tables) {
                placed[i] = place(i, if (changed) top else item.top)
                changed = true
            } else if (changed) {
                item.top = top
            }
            top = placed[i].bottom + gapAfter(i)
        }
        if (!changed) return
        nextTop = top
        if (scrollY > 0) scrollTo(0, (placed[anchorBlock].top - fromTop).coerceIn(0, maxScroll()))
        actionMode?.invalidateContentRect()
        invalidate()
    }

    /** After access to a folder has been given. */
    fun reloadImages() {
        images?.retry()
        relayoutKeepingPlace()
    }

    // Sideways scrolling

    private fun offset(item: Placed) = (sideways[item.sidewaysKey] ?: 0).coerceIn(0, item.overflow)

    /** The block at this height, if it is wider than the screen. */
    private fun wideBlockAt(y: Float): Int? {
        if (placed.isEmpty()) return null
        val documentY = y.toInt() + scrollY
        val index = blockAtHeight(documentY)
        val item = placed[index]
        return index.takeIf { item.overflow > 0 && documentY >= item.top && documentY < item.bottom }
    }

    private fun scrollSideways(block: Int, distance: Int) {
        val item = placed.getOrNull(block) ?: return
        sideways[item.sidewaysKey] = (offset(item) + distance).coerceIn(0, item.overflow)
        actionMode?.invalidateContentRect()
        invalidate()
    }

    private fun contentHeight() = nextTop + size(Sizes.PAGE_MARGIN)

    private fun maxScroll() = (contentHeight() - height).coerceAtLeast(0)

    /** Binary search for the first block that reaches below the given height. */
    private fun blockAtHeight(y: Int): Int {
        var low = 0
        var high = placed.size
        while (low < high) {
            val middle = (low + high) / 2
            if (placed[middle].bottom <= y) low = middle + 1 else high = middle
        }
        return low.coerceAtMost((placed.size - 1).coerceAtLeast(0))
    }

    /** The first block below the bar at the top of the screen. */
    private fun firstVisible() = blockAtHeight(scrollY + if (scrollY > 0) topInset else 0)

    fun scrollToBlock(index: Int) {
        if (index !in blocks.indices) return
        // A target inside closed sections opens them.
        for (fold in blocks[index].folds) if (!document.folds[fold - 1]) toggleFold(fold)
        ensurePlaced(index)
        scroller.forceFinished(true)
        while (placed.size < blocks.size && nextTop < placed[index].top + height) placeNext()
        scrollTo(0, (placed[index].top - topInset - size(Sizes.BLOCK_GAP)).coerceIn(0, maxScroll()))
        invalidate()
    }

    // Folded sections

    /** Opens or closes a <details> section, leaving the page where it is. */
    private fun toggleFold(fold: Int) {
        clearSelection()
        document.toggle(fold)
        val head = blocks.indexOfFirst { it.foldHead == fold }
        if (head >= 0 && head < placed.size) {
            val y = scrollY
            val top = placed[head].top
            while (placed.size > head) placed.removeAt(placed.size - 1)
            nextTop = top
            while (placed.size < blocks.size && nextTop < y + 2 * height) placeNext()
            scrollTo(0, y.coerceIn(0, maxScroll()))
            removeCallbacks(layoutSlice)
            if (placed.size < blocks.size) postOnAnimation(layoutSlice)
        }
        if (query.isNotEmpty()) find(query)
        invalidate()
    }

    // Find

    /** Highlights every match and moves to the first one from the screen down. Returns the count. */
    fun find(query: String): Int {
        this.query = query
        val found = ArrayList<Match>()
        if (query.isNotEmpty()) {
            blocks.forEachIndexed { index, block ->
                // Closed folds are not searched, as on Windows.
                if (document.hidden(block)) return@forEachIndexed
                var at = block.text.indexOf(query, 0, ignoreCase = true)
                while (at >= 0 && found.size < MAX_MATCHES) {
                    found.add(Match(index, at, at + query.length))
                    at = block.text.indexOf(query, at + query.length, ignoreCase = true)
                }
            }
        }
        matches = found
        val top = topBlock
        currentMatch = found.indexOfFirst { it.block >= top }.coerceAtLeast(0)
        showCurrentMatch()
        invalidate()
        return found.size
    }

    /** Moves to the next or previous match and returns its number, counting from 1. */
    fun moveMatch(step: Int): Int {
        if (matches.isEmpty()) return 0
        currentMatch = (currentMatch + step + matches.size) % matches.size
        showCurrentMatch()
        invalidate()
        return currentMatch + 1
    }

    val matchNumber get() = if (matches.isEmpty()) 0 else currentMatch + 1

    private fun showCurrentMatch() {
        val match = matches.getOrNull(currentMatch) ?: return
        ensurePlaced(match.block)
        val item = placed.getOrNull(match.block) ?: return
        val piece = pieceAt(item, match.start) ?: return
        val layout = piece.layout
        val local = (match.start - piece.start).coerceIn(0, layout.text.length)
        val line = layout.getLineForOffset(local)
        val y = item.top + piece.y + layout.getLineTop(line)
        if (y < scrollY + topInset || y + layout.getLineBottom(line) - layout.getLineTop(line) > scrollY + height) {
            while (placed.size < blocks.size && nextTop < y + height) placeNext()
            scroller.forceFinished(true)
            scrollTo(0, (y - height / 3).coerceIn(0, maxScroll()))
        }
        if (item.overflow > 0) {
            val x = piece.x + layout.getPrimaryHorizontal(local).toInt()
            if (x - offset(item) < item.left || x - offset(item) > item.right - dp(48f)) {
                sideways[item.sidewaysKey] = (x - item.left - (item.right - item.left) / 3).coerceIn(0, item.overflow)
            }
        }
    }

    // Selection

    /** The run of text that holds a position: pieces are in text order. */
    private fun pieceAt(item: Placed, offset: Int) =
        item.pieces.lastOrNull { it.start <= offset } ?: item.pieces.firstOrNull()

    /** The run of text under a horizontal position: table cells sit side by side. */
    private fun pieceUnder(item: Placed, contentX: Float): Piece? {
        val padding = if (item.block.row != null) size(Sizes.CELL_PADDING_X) else 0
        return item.pieces.lastOrNull { it.x - padding <= contentX } ?: item.pieces.firstOrNull()
    }

    private fun spotAt(x: Float, y: Float): Spot? {
        if (placed.isEmpty()) return null
        val documentY = y.toInt() + scrollY
        val index = blockAtHeight(documentY)
        val item = placed[index]
        val contentX = x + offset(item)
        val piece = pieceUnder(item, contentX) ?: return Spot(index, 0)
        val layout = piece.layout
        val line = layout.getLineForVertical((documentY - item.top - piece.y).coerceIn(0, layout.height))
        return Spot(index, piece.start + layout.getOffsetForHorizontal(line, contentX - piece.x))
    }

    /** A tap on a link opens it, on a picture that needs a folder asks for it. */
    private fun tap(x: Float, y: Float) {
        val fold = blockAt(y)?.foldHead ?: 0
        if (fold > 0) {
            toggleFold(fold)
            return
        }
        val spans = spansUnder(x, y)
        val picture = spans.firstOrNull { it.flags and Span.IMAGE != 0 }?.let { document.links.getOrNull(it.image) }
        val link = spans.firstOrNull { it.flags and Span.LINK != 0 }?.let { document.links.getOrNull(it.link) }
        val state = picture?.let { images?.state(it) }
        when {
            state == Images.State.NeedsFolder -> onFolderNeeded?.invoke()
            link != null -> onLink?.invoke(link)
            state == Images.State.Web -> onLink?.invoke(picture)
            else -> onTap?.invoke()
        }
    }

    private fun blockAt(y: Float): Block? {
        if (placed.isEmpty()) return null
        val documentY = y.toInt() + scrollY
        val item = placed[blockAtHeight(documentY)]
        return item.block.takeIf { documentY >= item.top && documentY < item.bottom }
    }

    /** The styled runs covering the character under the finger. */
    private fun spansUnder(x: Float, y: Float): List<Span> {
        if (placed.isEmpty()) return emptyList()
        val documentY = y.toInt() + scrollY
        val item = placed[blockAtHeight(documentY)]
        val contentX = x + offset(item)
        val piece = pieceUnder(item, contentX) ?: return emptyList()
        val layout = piece.layout
        val localY = documentY - item.top - piece.y
        if (localY < 0 || localY > layout.height) return emptyList()
        val localX = contentX - piece.x
        val line = layout.getLineForVertical(localY)
        if (localX < layout.getLineLeft(line) || localX > layout.getLineRight(line)) return emptyList()
        // The nearest boundary may be just past the character that was touched.
        var at = layout.getOffsetForHorizontal(line, localX)
        if (at > layout.getLineStart(line) && layout.getPrimaryHorizontal(at) > localX) at--
        val offset = piece.start + at
        return item.block.spans.filter { offset >= it.start && offset < it.end }
    }

    private fun selectWord(x: Float, y: Float) {
        val spot = spotAt(x, y) ?: return
        val text = blocks[spot.block].text
        if (text.isEmpty()) return
        val words = BreakIterator.getWordInstance()
        words.setText(text)
        val offset = spot.offset.coerceIn(0, text.length - 1)
        var end = words.following(offset)
        if (end == BreakIterator.DONE) end = text.length
        var start = words.previous()
        if (start == BreakIterator.DONE) start = 0
        anchor = Spot(spot.block, start)
        focus = Spot(spot.block, end)
        performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
        startActions()
        invalidate()
    }

    fun clearSelection() {
        anchor = null
        focus = null
        draggingHandle = false
        actionMode?.finish()
        invalidate()
    }

    private fun selection(): Pair<Spot, Spot>? {
        val a = anchor ?: return null
        val b = focus ?: return null
        return if (a <= b) a to b else b to a
    }

    private fun selectAll() {
        if (blocks.isEmpty()) return
        anchor = Spot(0, 0)
        focus = Spot(blocks.size - 1, blocks.last().text.length)
        invalidate()
        actionMode?.invalidateContentRect()
    }

    private fun selectedText(): String {
        val (start, end) = selection() ?: return ""
        val out = StringBuilder()
        for (i in start.block..end.block) {
            if (document.hidden(blocks[i])) continue
            val text = blocks[i].text
            val from = if (i == start.block) start.offset.coerceAtMost(text.length) else 0
            val to = if (i == end.block) end.offset.coerceAtMost(text.length) else text.length
            if (i > start.block && out.isNotEmpty()) {
                // Rows of one table are lines of it, not paragraphs.
                val sameTable = blocks[i].row != null && blocks[i].row?.table === blocks[i - 1].row?.table
                out.append(if (sameTable || blocks[i - 1].continues) "\n" else "\n\n")
            }
            out.append(text, from, to.coerceAtLeast(from))
        }
        return out.toString().replace("￼", "")
    }

    /** Where the handle for a position sits, in screen coordinates. */
    private fun handlePoint(spot: Spot): Pair<Float, Float>? {
        val item = placed.getOrNull(spot.block) ?: return null
        val piece = pieceAt(item, spot.offset) ?: return null
        val layout = piece.layout
        val local = (spot.offset - piece.start).coerceIn(0, layout.text.length)
        val line = layout.getLineForOffset(local)
        var x = piece.x + layout.getPrimaryHorizontal(local) - offset(item)
        // A handle whose text is scrolled out of sight waits at the edge.
        if (item.overflow > 0) x = x.coerceIn(item.left.toFloat(), item.right.toFloat())
        val y = item.top + piece.y + layout.getLineBottom(line) - scrollY
        return x to y.toFloat()
    }

    private fun moveFocus(x: Float, y: Float) {
        // The finger is on the handle, below the line it belongs to.
        val spot = spotAt(x, y - dp(28f)) ?: return
        if (spot != anchor && spot != focus) {
            focus = spot
            invalidate()
        }
    }

    private fun startDrag(x: Float, y: Float): Boolean {
        val (start, end) = selection() ?: return false
        val reach = dp(32f)
        fun near(point: Pair<Float, Float>?) =
            point != null && abs(point.first - x) < reach && abs(point.second + dp(10f) - y) < reach
        when {
            near(handlePoint(end)) -> {
                anchor = start
                focus = end
            }
            near(handlePoint(start)) -> {
                anchor = end
                focus = start
            }
            else -> return false
        }
        draggingHandle = true
        actionMode?.hide(Long.MAX_VALUE / 2)
        postOnAnimation(autoScroll)
        return true
    }

    private fun startActions() {
        if (actionMode != null) {
            actionMode?.invalidateContentRect()
            return
        }
        val callback = object : ActionMode.Callback2() {
            override fun onCreateActionMode(mode: ActionMode, menu: Menu): Boolean {
                menu.add(0, ACTION_COPY, 0, android.R.string.copy)
                menu.add(0, ACTION_SHARE, 1, R.string.share)
                menu.add(0, ACTION_SELECT_ALL, 2, android.R.string.selectAll)
                return true
            }

            override fun onPrepareActionMode(mode: ActionMode, menu: Menu) = false

            override fun onActionItemClicked(mode: ActionMode, item: MenuItem): Boolean {
                when (item.itemId) {
                    ACTION_COPY -> {
                        (context as MainActivity).copy(selectedText())
                        clearSelection()
                    }
                    ACTION_SHARE -> {
                        (context as MainActivity).share(selectedText())
                        clearSelection()
                    }
                    ACTION_SELECT_ALL -> selectAll()
                }
                return true
            }

            override fun onDestroyActionMode(mode: ActionMode) {
                actionMode = null
                anchor = null
                focus = null
                invalidate()
            }

            override fun onGetContentRect(mode: ActionMode, view: View, outRect: Rect) {
                val (start, end) = selection() ?: return
                val top = handlePoint(start)?.second ?: 0f
                val bottom = handlePoint(end)?.second ?: height.toFloat()
                val line = dp(28f)
                outRect.set(
                    0, (top - line).toInt().coerceIn(topInset, height),
                    width, (bottom + line).toInt().coerceIn(topInset, height)
                )
            }
        }
        actionMode = startActionMode(callback, ActionMode.TYPE_FLOATING)
    }

    // Drawing

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        if (w != oldw) relayoutKeepingPlace()
    }

    override fun onScrollChanged(l: Int, t: Int, oldl: Int, oldt: Int) {
        super.onScrollChanged(l, t, oldl, oldt)
        actionMode?.invalidateContentRect()
        onScrolled?.invoke(t - oldt, t)
    }

    override fun onDraw(canvas: Canvas) {
        if (placed.isEmpty()) return
        val selected = selection()
        drawBlocks(canvas, scrollY, scrollY + height, selected)
        if (selected != null) {
            drawHandle(canvas, selected.first, -1)
            drawHandle(canvas, selected.second, 1)
        }
        onFirstText?.let {
            onFirstText = null
            post(it)
        }
    }

    private fun drawBlocks(canvas: Canvas, from: Int, end: Int, selected: Pair<Spot, Spot>?) {
        val quoteStep = size(Sizes.QUOTE_INDENT)
        var i = blockAtHeight(from)
        while (i < placed.size && placed[i].top < end) {
            val index = i++
            val item = placed[index]
            val block = item.block
            if (item.height == 0) continue  // folded away
            val top = item.top.toFloat()
            val bottom = item.bottom.toFloat()
            // Bars run through the gap so that a quote reads as one piece.
            val barBottom = if ((blocks.getOrNull(index + 1)?.quoteDepth ?: 0) > 0) item.bottom + gapAfter(index)
                else item.bottom
            for (q in 0 until block.quoteDepth) {
                val x = (columnLeft + q * quoteStep).toFloat()
                canvas.drawRect(x, top, x + dp(3f), barBottom.toFloat(), rule)
            }
            if (block.kind == BlockKind.RULE) {
                canvas.drawRect(item.left.toFloat(), top, item.right.toFloat(), bottom, rule)
                continue
            }
            if (block.kind == BlockKind.CODE && !document.plain) {
                canvas.drawRect(item.left.toFloat(), top, item.right.toFloat(), bottom, codeBackground)
            }
            val shift = offset(item)
            canvas.save()
            // Only wide blocks are clipped, so nothing else loses a stray accent or italic edge.
            if (item.overflow > 0) canvas.clipRect(item.left.toFloat(), top, item.right.toFloat(), bottom)
            canvas.translate(-shift.toFloat(), 0f)
            if (block.row != null) drawRowBackground(canvas, item)
            for (piece in item.pieces) {
                canvas.save()
                canvas.translate(piece.x.toFloat(), (item.top + piece.y).toFloat())
                drawHighlights(canvas, piece, index, selected)
                piece.layout.draw(canvas)
                canvas.restore()
            }
            canvas.restore()
            if (item.overflow > 0 && blocks.getOrNull(index + 1)?.row?.table !== (block.row?.table ?: Unit)) {
                drawScrollThumb(canvas, item, shift)
            }
        }
    }

    /** Header and alternate-row shading, and the lines around the cells. */
    private fun drawRowBackground(canvas: Canvas, item: Placed) {
        val row = item.block.row ?: return
        val widths = item.columns ?: return
        val padding = size(Sizes.CELL_PADDING_X)
        val line = dp(1f).coerceAtLeast(1).toFloat()
        val left = item.left.toFloat()
        val top = item.top.toFloat()
        val bottom = item.bottom.toFloat()
        val right = left + widths.sumOf { it + 2 * padding }
        if (row.header) canvas.drawRect(left, top, right, bottom, tableHeadBackground)
        else if (row.number % 2 == 0) canvas.drawRect(left, top, right, bottom, zebraBackground)
        if (row.number == 0) canvas.drawRect(left, top, right, top + line, rule)
        canvas.drawRect(left, bottom - line, right, bottom, rule)
        var x = left
        canvas.drawRect(x, top, x + line, bottom, rule)
        for (width in widths) {
            x += width + 2 * padding
            canvas.drawRect(x - line, top, x, bottom, rule)
        }
    }

    /** A short bar under a wide block, showing that there is more to the side. */
    private fun drawScrollThumb(canvas: Canvas, item: Placed, shift: Int) {
        val view = (item.right - item.left).toFloat()
        val all = view + item.overflow
        val start = item.left + view * shift / all
        val thick = dp(3f).toFloat()
        val bottom = item.bottom + if (item.block.row != null) thick + dp(3f) else -dp(3f).toFloat()
        canvas.drawRoundRect(start, bottom - thick, start + view * view / all, bottom, thick, thick, scrollThumb)
    }

    private fun drawHighlights(canvas: Canvas, piece: Piece, index: Int, selected: Pair<Spot, Spot>?) {
        val layout = piece.layout
        val length = layout.text.length
        fun highlight(start: Int, end: Int, paint: Paint) {
            val from = (start - piece.start).coerceIn(0, length)
            val to = (end - piece.start).coerceIn(0, length)
            if (from >= to) return
            val path = Path()
            layout.getSelectionPath(from, to, path)
            canvas.drawPath(path, paint)
        }
        // Matches are in block order, so find this block's first one quickly.
        var m = matches.binarySearch { if (it.block < index) -1 else 1 }.let { -it - 1 }
        while (m < matches.size && matches[m].block == index) {
            highlight(matches[m].start, matches[m].end, if (m == currentMatch) currentFindPaint else findPaint)
            m++
        }
        val (start, end) = selected ?: return
        if (index < start.block || index > end.block) return
        highlight(
            if (index == start.block) start.offset else 0,
            if (index == end.block) end.offset else blocks[index].text.length,
            selectionPaint
        )
    }

    /** A round handle hanging below the end of the selection, leaning away from it. */
    private fun drawHandle(canvas: Canvas, spot: Spot, side: Int) {
        val (x, y) = handlePoint(spot) ?: return
        val radius = dp(10f).toFloat()
        val top = y + scrollY
        val centre = x + side * radius
        canvas.drawCircle(centre, top + radius, radius, handlePaint)
        canvas.drawRect(RectF(minOf(x, centre), top, maxOf(x, centre), top + radius), handlePaint)
    }

    override fun draw(canvas: Canvas) {
        super.draw(canvas)
        var again = false
        if (!topEdge.isFinished) {
            canvas.save()
            canvas.translate(0f, scrollY.toFloat())
            topEdge.setSize(width, height)
            again = topEdge.draw(canvas)
            canvas.restore()
        }
        if (!bottomEdge.isFinished) {
            canvas.save()
            canvas.translate(-width.toFloat(), (scrollY + height).toFloat())
            canvas.rotate(180f, width.toFloat(), 0f)
            bottomEdge.setSize(width, height)
            again = bottomEdge.draw(canvas) || again
            canvas.restore()
        }
        if (again) postInvalidateOnAnimation()
    }

    // Printing

    private var paperHeight = Int.MAX_VALUE

    /** Starts laying the document out for a page of this size, in this view's pixels. */
    fun startPaper(width: Int, height: Int) {
        columnWidth = width.coerceAtLeast(1)
        columnLeft = 0
        paperHeight = height.coerceAtLeast(1)
        placed.clear()
        tableColumns.clear()
        nextTop = 0
    }

    /** Lays out more of the document; true once it is all done. */
    fun placeSome(millis: Int): Boolean {
        val deadline = SystemClock.uptimeMillis() + millis
        while (placed.size < blocks.size && SystemClock.uptimeMillis() < deadline) placeNext()
        return placed.size == blocks.size
    }

    /** Where each page starts, and where the last one ends. Lines are never cut in two. */
    fun pageBreaks(): List<Int> {
        // Every height a page may end at: between blocks and between lines.
        val allowed = ArrayList<Int>()
        placed.forEachIndexed { i, item ->
            if (item.height == 0) return@forEachIndexed
            // A heading stays with what follows it.
            val heading = i > 0 && blocks[i - 1].kind == BlockKind.HEADING
            if (!heading) allowed.add(item.top)
            val only = item.pieces.singleOrNull() ?: return@forEachIndexed
            if (item.block.kind == BlockKind.HEADING) return@forEachIndexed
            for (line in 1 until only.layout.lineCount) allowed.add(item.top + only.y + only.layout.getLineTop(line))
        }
        val total = placed.lastOrNull()?.bottom ?: 0
        val breaks = arrayListOf(0)
        var at = 0
        var next = 0
        while (total - breaks.last() > paperHeight) {
            val start = breaks.last()
            val limit = start + paperHeight
            while (next < allowed.size && allowed[next] <= limit) {
                at = allowed[next]
                next++
            }
            // Something taller than a page has to be cut.
            breaks.add(if (at > start) at else limit)
        }
        breaks.add(maxOf(total, breaks.last()))
        return breaks
    }

    fun drawPage(canvas: Canvas, from: Int, to: Int) {
        if (placed.isEmpty()) return
        canvas.save()
        canvas.translate(0f, -from.toFloat())
        // A little room at the sides for letters that lean out.
        canvas.clipRect(-dp(4f), from, columnWidth + dp(4f), to)
        drawBlocks(canvas, from, to, null)
        canvas.restore()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val lifted = event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL
        if (event.actionMasked == MotionEvent.ACTION_DOWN && startDrag(event.x, event.y)) {
            dragX = event.x
            dragY = event.y
            return true
        }
        if (draggingHandle) {
            dragX = event.x
            dragY = event.y
            if (lifted) {
                draggingHandle = false
                actionMode?.hide(0)
                actionMode?.invalidateContentRect()
            } else {
                moveFocus(event.x, event.y)
            }
            return true
        }
        pinch.onTouchEvent(event)
        if (!pinch.isInProgress) gestures.onTouchEvent(event)
        if (lifted) {
            topEdge.onRelease()
            bottomEdge.onRelease()
            postInvalidateOnAnimation()
        }
        return true
    }

    override fun computeScroll() {
        if (sidewaysScroller.computeScrollOffset()) {
            val item = placed.getOrNull(flingSideways)
            if (item != null) {
                sideways[item.sidewaysKey] = sidewaysScroller.currX
                actionMode?.invalidateContentRect()
                postInvalidateOnAnimation()
            }
        }
        if (scroller.computeScrollOffset()) {
            val y = scroller.currY
            if (y <= 0 && scrollY > 0) topEdge.onAbsorb(scroller.currVelocity.toInt())
            if (y >= maxScroll() && scrollY < maxScroll()) bottomEdge.onAbsorb(scroller.currVelocity.toInt())
            scrollTo(0, y)
            awakenScrollBars()
            postInvalidateOnAnimation()
        }
    }

    override fun computeVerticalScrollRange() = contentHeight()

    override fun onDetachedFromWindow() {
        removeCallbacks(layoutSlice)
        removeCallbacks(autoScroll)
        images?.close()
        super.onDetachedFromWindow()
    }

    private companion object {
        const val ACTION_COPY = 1
        const val ACTION_SHARE = 2
        const val ACTION_SELECT_ALL = 3
        const val MAX_MATCHES = 5000
        const val MAX_TABS = 24
        const val MEASURED_ROWS = 200
        const val READABLE_COLUMN = 88f  // dp: narrower than this, scroll rather than squeeze
    }
}

/** Draws a run in another font, keeping bold and italic. */
private class FontSpan(private val font: Typeface) : MetricAffectingSpan() {
    private fun apply(paint: TextPaint) {
        paint.typeface = Typeface.create(font, paint.typeface?.style ?: Typeface.NORMAL)
    }

    override fun updateDrawState(paint: TextPaint) = apply(paint)
    override fun updateMeasureState(paint: TextPaint) = apply(paint)
}
