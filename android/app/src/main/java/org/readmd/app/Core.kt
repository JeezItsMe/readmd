package org.readmd.app

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Same order as readmd::BlockKind in the core. */
enum class BlockKind { HEADING, PARAGRAPH, CODE, RULE, TABLE }

/** A styled run of a block's text. The flag values are readmd::SpanFlag. */
class Span(val start: Int, val end: Int, val flags: Int, val link: Int, val image: Int) {
    companion object {
        const val BOLD = 1
        const val ITALIC = 2
        const val STRIKE = 4
        const val CODE = 8
        const val LINK = 16
        const val IMAGE = 32
        const val SUPERSCRIPT = 64
    }
}

class Block(
    val kind: BlockKind,
    val level: Int,
    val listDepth: Int,
    val quoteDepth: Int,
    val text: String,
    val spans: List<Span>,
    /** Set on table blocks: each one is a row. */
    val row: Row? = null,
)

/** What the rows of one table share. */
class Table(val align: IntArray)

/** A table row. Cell i is the text from starts[i] to ends[i]. */
class Row(val table: Table, val header: Boolean, val number: Int, val starts: IntArray, val ends: IntArray)

class Document(val blocks: List<Block>, val links: List<String>)

/** Indexes of Theme.colors; same order as readmd::theme::Color. */
object Colors {
    const val TEXT = 0
    const val MUTED = 1
    const val LINK = 2
    const val CODE_BACKGROUND = 3
    const val INLINE_CODE_BACKGROUND = 4
    const val RULE = 5
    const val TABLE_HEAD = 6
    const val ZEBRA = 7
    const val SELECTION = 8
    const val BACKGROUND = 12
    const val SIDEBAR = 13
    const val ACCENT = 14
    const val FIND = 15
    const val FIND_CURRENT = 16
}

/** Indexes of Theme.sizes; same order as readmd::theme::Size. */
object Sizes {
    const val HEADING_1 = 0
    const val BODY = 6
    const val CODE = 7
    const val LINE_SPACING = 8
    const val PAGE_MARGIN = 9
    const val BLOCK_GAP = 10
    const val CODE_PADDING = 11
    const val QUOTE_INDENT = 12
    const val LIST_INDENT = 13
    const val MAX_WIDTH = 14
    const val CELL_PADDING_X = 15
    const val CELL_PADDING_Y = 16
}

class Theme(val dark: Boolean, val colors: IntArray, val sizes: FloatArray)

/** The shared C++ core. The format of parse()'s result is described in readmd_jni.cpp. */
object Core {
    init {
        System.loadLibrary("readmd")
    }

    private external fun parse(utf8: ByteArray): ByteArray?
    private external fun colors(dark: Boolean): IntArray
    private external fun sizes(): FloatArray

    fun theme(dark: Boolean) = Theme(dark, colors(dark), sizes())

    fun document(markdown: String): Document? {
        val data = parse(markdown.toByteArray(Charsets.UTF_8)) ?: return null
        val buffer = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        fun byte() = buffer.get().toInt() and 0xFF
        fun string(): String {
            val length = buffer.int
            val value = String(data, buffer.position(), length, Charsets.UTF_8)
            buffer.position(buffer.position() + length)
            return value
        }
        var table: Table? = null
        var rowNumber = 0
        val blocks = List(buffer.int) {
            val kind = BlockKind.entries[byte()]
            val level = byte()
            val lists = byte()
            val quotes = byte()
            val text = string()
            val spans = List(buffer.int) { Span(buffer.int, buffer.int, byte(), buffer.int, buffer.int) }
            var row: Row? = null
            if (kind == BlockKind.TABLE) {
                val columns = buffer.int
                val align = IntArray(columns)
                val starts = IntArray(columns)
                val ends = IntArray(columns)
                for (c in 0 until columns) {
                    align[c] = byte()
                    starts[c] = buffer.int
                    ends[c] = buffer.int
                }
                if (level and FIRST_ROW != 0) {
                    table = Table(align)
                    rowNumber = 0
                }
                row = Row(table!!, level and HEADER_ROW != 0, rowNumber++, starts, ends)
            }
            Block(kind, level, lists, quotes, text, spans, row)
        }
        return Document(blocks, List(buffer.int) { string() })
    }

    // As in readmd_jni.cpp.
    private const val HEADER_ROW = 1
    private const val FIRST_ROW = 2
}
