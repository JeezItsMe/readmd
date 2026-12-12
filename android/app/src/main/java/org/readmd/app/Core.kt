package org.readmd.app

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Same order as readmd::BlockKind in the core. */
enum class BlockKind { HEADING, PARAGRAPH, CODE, RULE, TABLE }

class Block(val kind: BlockKind, val level: Int, val text: String)

/** The shared C++ core. The format of parse()'s result is described in readmd_jni.cpp. */
object Core {
    init {
        System.loadLibrary("readmd")
    }

    private external fun parse(utf8: ByteArray): ByteArray?

    fun blocks(markdown: String): List<Block>? {
        val data = parse(markdown.toByteArray(Charsets.UTF_8)) ?: return null
        val buffer = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        return List(buffer.int) {
            val kind = BlockKind.entries[buffer.get().toInt()]
            val level = buffer.get().toInt()
            val length = buffer.int
            val text = String(data, buffer.position(), length, Charsets.UTF_8)
            buffer.position(buffer.position() + length)
            Block(kind, level, text)
        }
    }
}
