package org.readmd.app

import android.content.ContentResolver
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import java.io.File

/**
 * Finds files next to the document, for pictures and links. Android gives an app
 * one file at a time, so this works once the reader has shared the folder.
 */
object Folders {
    /** [uri] is null if there is no such file; [needsFolder] if no shared folder holds the document. */
    class Found(val uri: Uri?, val needsFolder: Boolean)

    /** `path` is relative to the document's folder, already decoded. */
    fun sibling(resolver: ContentResolver, document: Uri, path: String): Found {
        if (path.isEmpty() || path.startsWith("/")) return Found(null, false)
        if (document.scheme == "file") {
            val folder = File(document.path!!).parentFile!!.canonicalFile
            val file = File(folder, path).canonicalFile
            val inside = file.path.startsWith(folder.path + File.separator) && file.isFile
            return Found(if (inside) Uri.fromFile(file) else null, false)
        }
        var covered = false
        for (grant in resolver.persistedUriPermissions) {
            if (!DocumentsContract.isTreeUri(grant.uri)) continue
            val (holds, found) = find(resolver, grant.uri, document, path)
            covered = covered || holds
            if (found != null) return Found(found, false)
        }
        return Found(null, !covered)
    }

    private fun find(resolver: ContentResolver, tree: Uri, source: Uri, path: String): Pair<Boolean, Uri?> = runCatching {
        // On the phone's own storage, document ids are paths: "primary:Notes/a.md".
        if (source.authority == EXTERNAL_STORAGE && tree.authority == EXTERNAL_STORAGE) {
            val id = DocumentsContract.getDocumentId(source)
            val root = DocumentsContract.getTreeDocumentId(tree)
            val prefix = if (root.endsWith(":")) root else "$root/"
            if (!id.startsWith(prefix)) return false to null
            val volume = id.substringBefore(':')
            val parts = ArrayList(id.substringAfter(':').split('/').dropLast(1))
            for (part in path.split('/')) {
                when (part) {
                    "", "." -> {}
                    ".." -> if (parts.isEmpty()) return true to null else parts.removeAt(parts.size - 1)
                    else -> parts.add(part)
                }
            }
            val target = "$volume:${parts.joinToString("/")}"
            if (!target.startsWith(prefix)) return true to null
            val found = DocumentsContract.buildDocumentUriUsingTree(tree, target)
            return true to found.takeIf { runCatching { resolver.openInputStream(it)!!.close() }.isSuccess }
        }
        // Anything else ("Recent", "Downloads", other apps' providers) has ids that
        // say nothing about folders. The shared folder is the right one if it holds
        // a file with the document's name and size; then walk down by name.
        val self = nameAndSize(resolver, source) ?: return false to null
        var folder = DocumentsContract.getTreeDocumentId(tree)
        if (children(resolver, tree, folder)[self.first]?.second != self.second) return false to null
        for (part in path.split('/')) {
            if (part == "" || part == ".") continue
            folder = children(resolver, tree, folder)[part]?.first ?: return true to null
        }
        true to DocumentsContract.buildDocumentUriUsingTree(tree, folder)
    }.getOrDefault(false to null)

    private fun nameAndSize(resolver: ContentResolver, file: Uri): Pair<String, Long>? {
        val columns = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        return resolver.query(file, columns, null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) to it.getLong(1) else null
        }
    }

    /** Name to document id and size. */
    private fun children(resolver: ContentResolver, tree: Uri, folder: String): Map<String, Pair<String, Long>> {
        val list = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder)
        val columns = arrayOf(
            DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_SIZE,
        )
        val out = HashMap<String, Pair<String, Long>>()
        resolver.query(list, columns, null, null, null)?.use {
            while (it.moveToNext()) out[it.getString(0)] = it.getString(1) to it.getLong(2)
        }
        return out
    }

    private const val EXTERNAL_STORAGE = "com.android.externalstorage.documents"
}
