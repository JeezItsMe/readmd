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
        const val SUBSCRIPT = 128
        const val HIGHLIGHT = 256
        const val UNDERLINE = 512
        const val SYNTAX_KEYWORD = 2048
        const val SYNTAX_STRING = 4096
        const val SYNTAX_COMMENT = 8192
        const val SYNTAX_NUMBER = 16384
    }
}

class Block(
    val kind: BlockKind,
    val level: Int,
    val listDepth: Int,
    val quoteDepth: Int,
    /** Changes only on a fold line, whose triangle turns. */
    var text: String,
    var spans: List<Span>,
    /** Set on table blocks: each one is a row. */
    val row: Row? = null,
    /** The <details> sections this block is inside, and the one it opens and closes. */
    val folds: IntArray = IntArray(0),
    val foldHead: Int = 0,
    /** A run of a text file that the next block carries straight on. */
    val continues: Boolean = false,
) {
    fun copy() = Block(kind, level, listDepth, quoteDepth, text, spans, row, folds, foldHead, continues)
}

/** What the rows of one table share. */
class Table(val align: IntArray)

/** A table row. Cell i is the text from starts[i] to ends[i]. */
class Row(val table: Table, val header: Boolean, val number: Int, val starts: IntArray, val ends: IntArray)

class Document(
    val blocks: List<Block>,
    val links: List<String>,
    val folds: BooleanArray = BooleanArray(0),
    val plain: Boolean = false,
) {
    /** A copy with every section open, for printing. */
    fun unfolded(): Document {
        val copy = Document(blocks.map { it.copy() }, links, folds.clone(), plain)
        for (fold in 1..folds.size) if (!copy.folds[fold - 1]) copy.toggle(fold)
        return copy
    }

    fun hidden(block: Block) = block.folds.any { !folds[it - 1] }

    fun toggle(fold: Int) {
        folds[fold - 1] = !folds[fold - 1]
        for (block in blocks) if (block.foldHead == fold) block.text = block.text.replaceFirst(mark(!folds[fold - 1]), mark(folds[fold - 1]))
    }

    companion object {
        /** The triangle before a fold line. */
        fun mark(open: Boolean) = if (open) "▾ " else "▸ "
    }
}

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
    const val MARK = 17
    const val SYNTAX_KEYWORD = 18
    const val SYNTAX_STRING = 19
    const val SYNTAX_COMMENT = 20
    const val SYNTAX_NUMBER = 21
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

    private external fun parse(utf8: ByteArray, plain: Boolean): ByteArray?
    private external fun colors(dark: Boolean): IntArray
    private external fun sizes(): FloatArray

    /** Writes a report into [folder] if native code crashes. */
    external fun watchCrashes(folder: String, about: String)

    fun theme(dark: Boolean) = Theme(dark, colors(dark), sizes())

    /** `plain` is a text or log file, shown exactly as typed. */
    fun document(bytes: ByteArray, plain: Boolean = false): Document? {
        val data = parse(bytes, plain) ?: return null
        val buffer = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        fun byte() = buffer.get().toInt() and 0xFF
        fun string(): String {
            val length = buffer.int
            val value = String(data, buffer.position(), length, Charsets.UTF_8)
            buffer.position(buffer.position() + length)
            return value
        }
        val heads = ArrayList<Block>()
        var table: Table? = null
        var rowNumber = 0
        val blocks = List(buffer.int) {
            val kind = BlockKind.entries[byte()]
            val level = byte()
            val lists = byte()
            val quotes = byte()
            val folds = IntArray(byte()) { buffer.int }
            val foldHead = buffer.int
            val text = string()
            val spans = List(buffer.int) {
                Span(buffer.int, buffer.int, buffer.short.toInt() and 0xFFFF, buffer.int, buffer.int)
            }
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
            val continues = plain && level == CONTINUES
            Block(kind, level, lists, quotes, text, spans, row, folds, foldHead, continues)
                .also { if (foldHead > 0) heads.add(it) }
        }
        val links = List(buffer.int) { string() }
        val open = BooleanArray(buffer.int) { byte() != 0 }
        // A fold line gets its triangle and is bold all through.
        for (head in heads) {
            val mark = Document.mark(open[head.foldHead - 1])
            head.text = mark + head.text
            head.spans = listOf(Span(0, head.text.length, Span.BOLD, -1, -1))
        }
        return Document(blocks, links, open, plain)
    }

    // As in readmd_jni.cpp.
    private const val HEADER_ROW = 1
    private const val FIRST_ROW = 2
    private const val CONTINUES = 1
}
