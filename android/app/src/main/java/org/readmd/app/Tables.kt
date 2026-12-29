package org.readmd.app

import android.text.Layout
import android.text.TextPaint
import java.text.BreakIterator
import kotlin.math.ceil

/**
 * Column widths for one table, not counting cell padding. As in the Windows
 * app: the unwrapped widths if they fit. Otherwise the widest columns are
 * capped at a common limit, so short columns stay whole and only long text
 * wraps. No column goes below its longest word (or a readable minimum), so a
 * table with many columns ends up wider than the screen and scrolls sideways.
 */
fun columnWidths(
    cells: List<List<CharSequence>>, paints: List<TextPaint>, available: Int, readable: Int, roomy: Int, fit: Boolean,
): IntArray {
    val columns = cells.firstOrNull()?.size ?: return IntArray(0)
    val natural = IntArray(columns) { 1 }
    val minimum = IntArray(columns) { 1 }
    val words = BreakIterator.getLineInstance()
    cells.forEachIndexed { row, texts ->
        for (c in 0 until columns) {
            val text = texts[c]
            val paint = paints[row]
            natural[c] = maxOf(natural[c], ceil(Layout.getDesiredWidth(text, paint)).toInt() + 1)
            words.setText(text.toString())
            var start = words.first()
            var end = words.next()
            while (end != BreakIterator.DONE) {
                minimum[c] = maxOf(minimum[c], ceil(Layout.getDesiredWidth(text, start, end, paint)).toInt() + 1)
                start = end
                end = words.next()
            }
        }
    }
    for (c in 0 until columns) minimum[c] = maxOf(minimum[c], minOf(natural[c], readable))
    if (natural.sum() <= available) return natural
    // Paper cannot scroll: share the width out, breaking words if it has to.
    if (minimum.sum() > available && fit) {
        return IntArray(columns) { maxOf(1, (available.toLong() * minimum[it] / minimum.sum()).toInt()) }
    }
    // Scrolling sideways anyway: give long text room rather than a tall thin column.
    if (minimum.sum() > available) return IntArray(columns) { maxOf(minimum[it], minOf(natural[it], roomy)) }

    fun capped(c: Int, limit: Int) = maxOf(minimum[c], minOf(natural[c], limit))
    var low = 0
    var high = natural.max()
    while (low < high) {
        val middle = (low + high + 1) / 2
        if ((0 until columns).sumOf { capped(it, middle) } <= available) low = middle else high = middle - 1
    }
    return IntArray(columns) { capped(it, low) }
}
