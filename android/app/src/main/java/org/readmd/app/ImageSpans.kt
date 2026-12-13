package org.readmd.app

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.text.TextPaint
import android.text.TextUtils
import android.text.style.ReplacementSpan
import kotlin.math.ceil
import kotlin.math.roundToInt

/** A loaded picture, drawn in place of its alt text. */
class PictureSpan(
    private val bitmap: Bitmap, private val width: Int, private val height: Int, private val lineSpacing: Float,
) : ReplacementSpan() {
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG)

    override fun getSize(p: Paint, text: CharSequence?, start: Int, end: Int, fm: Paint.FontMetricsInt?): Int {
        if (fm != null) {
            // The layout multiplies line heights by the line spacing; undo that here.
            fm.ascent = -(height / lineSpacing).roundToInt()
            fm.top = fm.ascent
            fm.descent = 0
            fm.bottom = 0
        }
        return width
    }

    override fun draw(
        canvas: Canvas, text: CharSequence?, start: Int, end: Int, x: Float, top: Int, y: Int, bottom: Int, p: Paint,
    ) {
        canvas.drawBitmap(bitmap, null, RectF(x, top.toFloat(), x + width, (top + height).toFloat()), paint)
    }
}

/** Says what is there when a picture cannot be shown (yet). */
class PictureLabelSpan(private val label: String, private val color: Int, private val maxWidth: Int) : ReplacementSpan() {
    override fun getSize(paint: Paint, text: CharSequence?, start: Int, end: Int, fm: Paint.FontMetricsInt?): Int {
        if (fm != null) paint.getFontMetricsInt(fm)
        return minOf(ceil(paint.measureText(label)).toInt(), maxWidth)
    }

    override fun draw(
        canvas: Canvas, text: CharSequence?, start: Int, end: Int, x: Float, top: Int, y: Int, bottom: Int, paint: Paint,
    ) {
        val own = TextPaint(paint).apply { color = this@PictureLabelSpan.color }
        val shown = TextUtils.ellipsize(label, own, maxWidth.toFloat(), TextUtils.TruncateAt.END)
        canvas.drawText(shown, 0, shown.length, x, y.toFloat(), own)
    }
}
