package org.readmd.app

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Typeface
import android.os.Build
import android.os.SystemClock
import android.text.Layout
import android.text.StaticLayout
import android.text.TextDirectionHeuristics
import android.text.TextPaint
import android.util.TypedValue
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.View
import android.widget.EdgeEffect
import android.widget.OverScroller

/**
 * Draws a document with Android's own text engine and scrolls it.
 *
 * Only the first two screens are laid out before drawing; the rest follows in
 * short slices between frames. Only visible blocks are drawn.
 */
class DocumentView(context: Context) : View(context, null, android.R.attr.scrollViewStyle) {

    private class Placed(val block: Block, val layout: StaticLayout?, val top: Int, val bottom: Int)

    /** Called once after the first frame that shows document text. */
    var onFirstText: (() -> Unit)? = null

    private var blocks: List<Block> = emptyList()
    private val placed = ArrayList<Placed>()
    private var nextTop = 0
    private var columnLeft = 0
    private var columnWidth = 0
    private var pendingBlock = -1  // block to scroll to once there is a width

    private val scroller = OverScroller(context)
    private val topEdge = EdgeEffect(context)
    private val bottomEdge = EdgeEffect(context)

    private val textColor = context.getColor(R.color.text)
    private val body = paint(16f, Typeface.DEFAULT)
    private val code = paint(14f, Typeface.MONOSPACE)
    private val headings = floatArrayOf(30f, 24f, 20f, 17f, 16f, 15f)
        .map { paint(it, Typeface.DEFAULT_BOLD) }
    private val codeBackground = Paint().apply { color = context.getColor(R.color.code_background) }
    private val rule = Paint().apply { color = context.getColor(R.color.rule) }

    private val gestures = GestureDetector(context, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDown(e: MotionEvent): Boolean {
            scroller.forceFinished(true)
            return true
        }

        override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distanceX: Float, distanceY: Float): Boolean {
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
            scroller.fling(0, scrollY, 0, -velocityY.toInt(), 0, 0, 0, maxScroll())
            postInvalidateOnAnimation()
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

    init {
        isVerticalScrollBarEnabled = true
        setWillNotDraw(false)
    }

    /** Index of the block at the top of the screen, to restore the position later. */
    val topBlock: Int
        get() = if (placed.isEmpty()) pendingBlock.coerceAtLeast(0) else firstVisible()

    fun show(newBlocks: List<Block>, startBlock: Int = 0) {
        blocks = newBlocks
        pendingBlock = startBlock
        relayout()
    }

    private fun sp(value: Float) =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, value, resources.displayMetrics)

    private fun dp(value: Int) = (value * resources.displayMetrics.density).toInt()

    private fun paint(size: Float, face: Typeface) = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
        textSize = sp(size)
        typeface = face
        color = textColor
    }

    private fun relayout() {
        removeCallbacks(layoutSlice)
        scroller.forceFinished(true)
        placed.clear()
        nextTop = dp(20)
        scrollTo(0, 0)
        invalidate()
        if (width == 0 || blocks.isEmpty()) return

        columnWidth = minOf(width - 2 * dp(20), dp(860)).coerceAtLeast(1)
        columnLeft = (width - columnWidth) / 2

        val target = pendingBlock.coerceIn(0, blocks.size - 1)
        while (placed.size <= target) placeNext()
        val targetTop = if (target == 0) 0 else placed[target].top
        while (placed.size < blocks.size && nextTop < targetTop + 2 * height) placeNext()
        pendingBlock = -1
        scrollTo(0, targetTop.coerceIn(0, maxScroll()))
        if (placed.size < blocks.size) postOnAnimation(layoutSlice)
    }

    private fun placeNext() {
        val block = blocks[placed.size]
        val top = nextTop
        val layout: StaticLayout?
        val bottom: Int
        when (block.kind) {
            BlockKind.RULE -> {
                layout = null
                bottom = top + dp(1)
            }
            BlockKind.CODE -> {
                layout = textLayout(block.text, code, columnWidth - 2 * dp(12))
                bottom = top + layout.height + 2 * dp(12)
            }
            else -> {
                val paint = if (block.kind == BlockKind.HEADING) headings[(block.level - 1).coerceIn(0, 5)] else body
                layout = textLayout(block.text, paint, columnWidth)
                bottom = top + layout.height
            }
        }
        placed.add(Placed(block, layout, top, bottom))
        nextTop = bottom + dp(12)
    }

    private fun textLayout(text: String, paint: TextPaint, width: Int): StaticLayout {
        val builder = StaticLayout.Builder.obtain(text, 0, text.length, paint, width.coerceAtLeast(1))
            .setAlignment(Layout.Alignment.ALIGN_NORMAL)
            .setTextDirection(TextDirectionHeuristics.FIRSTSTRONG_LTR)
            .setLineSpacing(0f, 1.2f)
            .setBreakStrategy(Layout.BREAK_STRATEGY_HIGH_QUALITY)
        // Tall scripts such as Bangla need the line height of the font actually used.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) builder.setUseLineSpacingFromFallbacks(true)
        return builder.build()
    }

    private fun contentHeight() = nextTop + dp(20)

    private fun maxScroll() = (contentHeight() - height).coerceAtLeast(0)

    /** Binary search for the first block that reaches below the top of the screen. */
    private fun firstVisible(): Int {
        var low = 0
        var high = placed.size
        while (low < high) {
            val middle = (low + high) / 2
            if (placed[middle].bottom <= scrollY) low = middle + 1 else high = middle
        }
        return low.coerceAtMost((placed.size - 1).coerceAtLeast(0))
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        if (w != oldw) {
            if (placed.isNotEmpty()) pendingBlock = firstVisible()
            relayout()
        }
    }

    override fun onDraw(canvas: Canvas) {
        if (placed.isEmpty()) return
        val end = scrollY + height
        var i = firstVisible()
        while (i < placed.size && placed[i].top < end) {
            val item = placed[i++]
            val left = columnLeft.toFloat()
            var textLeft = left
            var textTop = item.top.toFloat()
            if (item.block.kind == BlockKind.CODE) {
                canvas.drawRect(left, textTop, left + columnWidth, item.bottom.toFloat(), codeBackground)
                textLeft += dp(12)
                textTop += dp(12)
            }
            val layout = item.layout
            if (layout == null) {
                canvas.drawRect(left, textTop, left + columnWidth, item.bottom.toFloat(), rule)
            } else {
                canvas.save()
                canvas.translate(textLeft, textTop)
                layout.draw(canvas)
                canvas.restore()
            }
        }
        onFirstText?.let {
            onFirstText = null
            post(it)
        }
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

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val handled = gestures.onTouchEvent(event)
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) {
            topEdge.onRelease()
            bottomEdge.onRelease()
            postInvalidateOnAnimation()
        }
        return handled
    }

    override fun computeScroll() {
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
        super.onDetachedFromWindow()
    }
}
