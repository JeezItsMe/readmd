// ReadMD for macOS: parsed document -> styled text for AppKit's text system.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Quotes, code blocks, tables and rules are NSTextBlocks, so selection, copy,
// find and printing come from the text system.
import AppKit

struct Heading {
    let level: Int
    let title: String
    let position: Int  // where it starts in the rendered text
}

let markdownExtensions = ["md", "markdown", "mdown", "mkd", "mkdn"]
let textExtensions = ["txt", "log"]  // shown exactly as typed
let readableExtensions = markdownExtensions + textExtensions

struct Rendered {
    let text: NSAttributedString
    /// Heading anchors ("#my-title") and where each one starts.
    let anchors: [String: Int]
    let headings: [Heading]  // levels 1 to 4, for the contents panel
    let folds: [Bool]        // which <details> sections are open
    let missedPicture: Bool  // a picture file beside the document did not load
}

final class Renderer {
    private let doc: OpaquePointer
    private let folder: URL?
    private let scale: CGFloat
    private let folderOnly: Bool  // Quick Look: pictures from the document's folder, and below it
    private let out = NSMutableAttributedString()
    private var anchors: [String: Int] = [:]
    private var headings: [Heading] = []
    private var slugCounts: [String: Int] = [:]
    private var quotes: [Int32: NSTextBlock] = [:]
    private var folds: [Bool] = []
    private var missedPicture = false  // a picture file that could not be read
    private var plain = false
    private var pictureLimit = CGFloat.greatestFiniteMagnitude  // the width of a printed page

    private init(doc: OpaquePointer, folder: URL?, scale: CGFloat, folderOnly: Bool) {
        self.doc = doc
        self.folder = folder
        self.scale = scale
        self.folderOnly = folderOnly
    }

    /// `folds` is what the reader has opened and closed; nil keeps the file's own.
    static func render(_ data: Data, folder: URL?, scale: CGFloat, folderOnly: Bool = false,
                       plain: Bool = false, folds: [Bool]? = nil, pictureLimit: CGFloat? = nil) -> Rendered? {
        let bytes = plain ? utf8(data) : data
        let opened: OpaquePointer? = bytes.withUnsafeBytes {
            plain ? readmd_open_plain($0.baseAddress, $0.count) : readmd_open($0.baseAddress, $0.count)
        }
        guard let doc = opened else { return nil }
        defer { readmd_close(doc) }
        let renderer = Renderer(doc: doc, folder: folder, scale: scale, folderOnly: folderOnly)
        renderer.plain = plain
        if let limit = pictureLimit { renderer.pictureLimit = limit }
        renderer.folds = (0..<readmd_fold_count(doc)).map { readmd_fold_open(doc, $0) != 0 }
        if let chosen = folds, chosen.count == renderer.folds.count { renderer.folds = chosen }
        for index in 0..<readmd_block_count(doc) { renderer.add(index) }
        return Rendered(text: renderer.out, anchors: renderer.anchors, headings: renderer.headings,
                        folds: renderer.folds, missedPicture: renderer.missedPicture)
    }

    /// Older tools write text in a code page. What isn't UTF-8 (or UTF-16 with
    /// its mark) is read as Windows-1252, as the Windows app does on English PCs.
    private static func utf8(_ data: Data) -> Data {
        if data.starts(with: [0xFF, 0xFE]) || data.starts(with: [0xFE, 0xFF]) { return data }
        if String(data: data, encoding: .utf8) != nil { return data }
        guard let text = String(data: data, encoding: .windowsCP1252) else { return data }
        return Data(text.utf8)
    }

    private func isOpen(_ fold: Int32) -> Bool {
        let i = Int(fold) - 1
        return i < 0 || i >= folds.count || folds[i]
    }

    private func metric(_ m: Theme.Metric) -> CGFloat { Theme.size(m) * scale }

    // MARK: - Blocks

    private func add(_ index: Int) {
        var block = readmd_block()
        readmd_get_block(doc, index, &block)
        for i in 0..<block.fold_count where !isOpen(block.folds![i]) { return }  // folded away

        var textBlocks: [NSTextBlock] = []
        var listDepth = 0
        for i in 0..<block.container_count {
            let id = block.containers![i]
            if id > 0 {
                textBlocks.append(quote(id, indent: CGFloat(listDepth) * metric(.listIndent)))
            } else {
                listDepth += 1
            }
        }
        let indent = CGFloat(listDepth) * metric(.listIndent)

        if block.fold_head > 0 {
            addSummary(block, blocks: textBlocks, indent: indent)
            return
        }

        switch Int(block.kind) {
        case README_HEADING: addHeading(block, index: index, blocks: textBlocks, indent: indent)
        case README_CODE: addCode(block, blocks: textBlocks, indent: indent)
        case README_RULE: addRule(blocks: textBlocks)
        case README_TABLE: addTable(block, index: index, blocks: textBlocks, indent: indent)
        default: addParagraph(block, blocks: textBlocks, indent: indent)
        }
    }

    private func paragraphStyle(blocks: [NSTextBlock], indent: CGFloat, gap: CGFloat) -> NSMutableParagraphStyle {
        let style = NSMutableParagraphStyle()
        style.textBlocks = blocks
        style.firstLineHeadIndent = indent
        style.headIndent = indent
        style.paragraphSpacing = gap
        style.lineHeightMultiple = Theme.size(.lineSpacing)
        return style
    }

    /// The line of a <details> section: clicking it opens or closes it.
    private func addSummary(_ block: readmd_block, blocks: [NSTextBlock], indent: CGFloat) {
        let size = metric(.body)
        let style = paragraphStyle(blocks: blocks, indent: indent, gap: metric(.blockGap))
        let start = out.length
        let title = (isOpen(block.fold_head) ? "\u{25BE} " : "\u{25B8} ")
            + string(block.content.text, block.content.length).replacingOccurrences(of: "\n", with: " ")
        out.append(NSAttributedString(string: title, attributes: [
            .font: Theme.font(size: size, mono: false, bold: true, italic: false),
            .foregroundColor: Theme.color(.link),
            .link: "readmd:fold:\(block.fold_head)",
        ]))
        finish(from: start, style: style, size: size)
    }

    private func addParagraph(_ block: readmd_block, blocks: [NSTextBlock], indent: CGFloat) {
        let size = metric(.body)
        let gap = block.tight != 0 ? size * 0.2 : metric(.blockGap)
        let style = paragraphStyle(blocks: blocks, indent: indent, gap: gap)
        let start = out.length
        if block.marker_present != 0 { addMarker(block, style: style, indent: indent) }
        append(block.content, size: size, bold: false, color: .text)
        finish(from: start, style: style, size: size)
    }

    private func addMarker(_ block: readmd_block, style: NSMutableParagraphStyle, indent: CGFloat) {
        let marker: String
        if block.marker_task >= 0 {
            marker = block.marker_task == 1 ? "\u{2611}" : "\u{2610}"
        } else if block.marker_ordered != 0 {
            marker = "\(block.marker_number)\(Character(UnicodeScalar(UInt8(bitPattern: block.marker_delimiter))))"
        } else {
            marker = "\u{2022}"
        }
        style.firstLineHeadIndent = max(0, indent - metric(.listIndent))
        style.tabStops = [NSTextTab(textAlignment: .left, location: indent)]
        out.append(NSAttributedString(string: marker + "\t", attributes: [
            .font: Theme.font(size: metric(.body), mono: false, bold: false, italic: false),
            .foregroundColor: Theme.color(.text),
        ]))
    }

    private func addHeading(_ block: readmd_block, index: Int, blocks: [NSTextBlock], indent: CGFloat) {
        let level = Int32(min(max(block.level, 1), 6))
        let size = metric(Theme.Metric(rawValue: level - 1)!)
        let style = paragraphStyle(blocks: blocks, indent: indent, gap: metric(.blockGap))
        style.paragraphSpacingBefore = out.length == 0 ? 0 : metric(.blockGap)

        let slug = String(cString: readmd_slug(doc, index))
        let seen = slugCounts[slug, default: 0]
        slugCounts[slug] = seen + 1
        anchors[seen == 0 ? slug : "\(slug)-\(seen)"] = out.length

        let start = out.length
        if level <= 4 {
            let title = string(block.content.text, block.content.length).replacingOccurrences(of: "\n", with: " ")
            headings.append(Heading(level: Int(level), title: title, position: start))
        }
        if block.marker_present != 0 { addMarker(block, style: style, indent: indent) }
        append(block.content, size: size, bold: true, color: .text)
        finish(from: start, style: style, size: size)
    }

    private func addCode(_ block: readmd_block, blocks: [NSTextBlock], indent: CGFloat) {
        var outer = blocks
        if !plain {
            let box = NSTextBlock()
            box.backgroundColor = Theme.color(.codeBackground)
            box.setContentWidth(100, type: .percentageValueType)
            box.setWidth(metric(.codePadding), type: .absoluteValueType, for: .padding)
            box.setWidth(indent, type: .absoluteValueType, for: .margin, edge: .minX)
            box.setWidth(metric(.blockGap), type: .absoluteValueType, for: .margin, edge: .maxY)
            outer.append(box)
        }
        let style = paragraphStyle(blocks: outer, indent: 0, gap: 0)
        style.lineHeightMultiple = 1
        let start = out.length
        let attributes: [NSAttributedString.Key: Any] = [
            .font: Theme.font(size: metric(.code), mono: true, bold: false, italic: false),
            .foregroundColor: Theme.color(.text),
        ]
        let content = block.content
        var done = 0
        func run(_ from: Int, _ to: Int, _ color: Theme.Role) {
            guard to > from else { return }
            var coloured = attributes
            coloured[.foregroundColor] = Theme.color(color)
            out.append(NSAttributedString(string: string(content.text! + from, to - from), attributes: coloured))
        }
        for i in 0..<content.span_count {
            let span = content.spans![i]
            let from = max(done, min(Int(span.start), content.length))
            let to = max(from, min(Int(span.end), content.length))
            run(done, from, .text)
            let color: Theme.Role = span.flags & 2048 != 0 ? .keyword : span.flags & 4096 != 0 ? .string
                : span.flags & 8192 != 0 ? .comment : span.flags & 16384 != 0 ? .number : .text
            run(from, to, color)
            done = to
        }
        run(done, content.length, .text)
        out.append(NSAttributedString(string: "\n", attributes: attributes))
        out.addAttribute(.paragraphStyle, value: style, range: NSRange(location: start, length: out.length - start))
    }

    private func addRule(blocks: [NSTextBlock]) {
        let line = NSTextBlock()
        line.setContentWidth(100, type: .percentageValueType)
        line.setBorderColor(Theme.color(.rule))
        line.setWidth(1, type: .absoluteValueType, for: .border, edge: .minY)
        line.setWidth(metric(.blockGap), type: .absoluteValueType, for: .margin, edge: .maxY)
        let style = paragraphStyle(blocks: blocks + [line], indent: 0, gap: 0)
        style.lineHeightMultiple = 1
        out.append(NSAttributedString(string: "\u{00A0}\n", attributes: [
            .font: NSFont.systemFont(ofSize: 2),
            .paragraphStyle: style,
        ]))
    }

    private func addTable(_ block: readmd_block, index: Int, blocks: [NSTextBlock], indent: CGFloat) {
        guard block.columns > 0, block.rows > 0 else { return }
        let table = NSTextTable()
        table.numberOfColumns = block.columns
        table.layoutAlgorithm = .automaticLayoutAlgorithm
        table.collapsesBorders = true
        table.setWidth(indent, type: .absoluteValueType, for: .margin, edge: .minX)

        let size = metric(.body)
        for row in 0..<block.rows {
            let header = readmd_row_is_header(doc, index, row) != 0
            for column in 0..<block.columns {
                let cell = NSTextTableBlock(table: table, startingRow: row, rowSpan: 1,
                                            startingColumn: column, columnSpan: 1)
                cell.setBorderColor(Theme.color(.rule))
                cell.setWidth(1, type: .absoluteValueType, for: .border)
                cell.setWidth(metric(.cellPaddingX), type: .absoluteValueType, for: .padding, edge: .minX)
                cell.setWidth(metric(.cellPaddingX), type: .absoluteValueType, for: .padding, edge: .maxX)
                cell.setWidth(metric(.cellPaddingY), type: .absoluteValueType, for: .padding, edge: .minY)
                cell.setWidth(metric(.cellPaddingY), type: .absoluteValueType, for: .padding, edge: .maxY)
                if header {
                    cell.backgroundColor = Theme.color(.tableHead)
                } else if row % 2 == 0 {
                    cell.backgroundColor = Theme.color(.zebra)
                }

                let style = paragraphStyle(blocks: blocks + [cell], indent: 0, gap: 0)
                switch readmd_column_align(doc, index, column) {
                case 2: style.alignment = .center
                case 3: style.alignment = .right
                default: break
                }
                var content = readmd_inline()
                readmd_get_cell(doc, index, row, column, &content)
                let start = out.length
                append(content, size: size, bold: header, color: .text)
                finish(from: start, style: style, size: size)
            }
        }
        // The text system ignores a margin under a table, so a short empty line makes the gap.
        let gap = paragraphStyle(blocks: blocks, indent: 0, gap: 0)
        gap.lineHeightMultiple = 1
        out.append(NSAttributedString(string: "\n", attributes: [
            .font: NSFont.systemFont(ofSize: metric(.blockGap) * 0.8),
            .paragraphStyle: gap,
        ]))
    }

    /// The box of one quote. Its paragraphs share it, so the bar runs unbroken.
    private func quote(_ id: Int32, indent: CGFloat) -> NSTextBlock {
        if let box = quotes[id] { return box }
        let box = NSTextBlock()
        box.setContentWidth(100, type: .percentageValueType)
        box.setBorderColor(Theme.color(.rule))
        box.setWidth(3, type: .absoluteValueType, for: .border, edge: .minX)
        box.setWidth(metric(.quoteIndent) - 3, type: .absoluteValueType, for: .padding, edge: .minX)
        box.setWidth(indent, type: .absoluteValueType, for: .margin, edge: .minX)
        quotes[id] = box
        return box
    }

    /// Ends the paragraph that began at `start` and gives all of it one style.
    private func finish(from start: Int, style: NSParagraphStyle, size: CGFloat) {
        out.append(NSAttributedString(string: "\n", attributes: [
            .font: Theme.font(size: size, mono: false, bold: false, italic: false),
        ]))
        let range = NSRange(location: start, length: out.length - start)
        var used = style
        // A line-height multiple would also stretch a picture, leaving a hole above it.
        if out.attributedSubstring(from: range).containsAttachments {
            let tight = style.mutableCopy() as! NSMutableParagraphStyle
            tight.lineHeightMultiple = 1
            used = tight
        }
        out.addAttribute(.paragraphStyle, value: used, range: range)
    }

    // MARK: - Text

    private func string(_ pointer: UnsafePointer<CChar>?, _ length: Int) -> String {
        guard let pointer = pointer, length > 0 else { return "" }
        return String(decoding: UnsafeRawBufferPointer(start: pointer, count: length), as: UTF8.self)
    }

    private func append(_ content: readmd_inline, size: CGFloat, bold: Bool, color: Theme.Role) {
        var done = 0
        for i in 0..<content.span_count {
            let span = content.spans![i]
            let start = min(Int(span.start), content.length)
            let end = min(Int(span.end), content.length)
            if start > done { appendRun(content, done, start, nil, size: size, bold: bold, color: color) }
            appendRun(content, start, end, span, size: size, bold: bold, color: color)
            done = max(done, end)
        }
        if done < content.length {
            appendRun(content, done, content.length, nil, size: size, bold: bold, color: color)
        }
    }

    private func appendRun(_ content: readmd_inline, _ start: Int, _ end: Int, _ span: readmd_span?,
                           size: CGFloat, bold: Bool, color: Theme.Role) {
        // A line break inside a paragraph must not start a new paragraph.
        let text = string(content.text! + start, end - start).replacingOccurrences(of: "\n", with: "\u{2028}")
        let flags = span?.flags ?? 0
        let isBold = bold || flags & 1 != 0
        let italic = flags & 2 != 0
        let code = flags & 8 != 0

        var attributes: [NSAttributedString.Key: Any] = [
            .font: Theme.font(size: code ? size * 0.9 : size, mono: code, bold: isBold, italic: italic),
            .foregroundColor: Theme.color(color),
        ]
        if flags & 4 != 0 { attributes[.strikethroughStyle] = NSUnderlineStyle.single.rawValue }
        if code { attributes[.backgroundColor] = Theme.color(.inlineCodeBackground) }
        if flags & (64 | 128) != 0 {  // superscript, subscript
            attributes[.font] = Theme.font(size: size * 0.72, mono: code, bold: isBold, italic: italic)
            attributes[.baselineOffset] = flags & 128 != 0 ? -0.16 * size : 0.34 * size
        }
        if flags & 256 != 0 { attributes[.backgroundColor] = Theme.color(.mark) }
        if flags & 512 != 0 { attributes[.underlineStyle] = NSUnderlineStyle.single.rawValue }
        if flags & 1024 != 0 { attributes[.foregroundColor] = Theme.color(.link) }  // a footnote number
        if flags & 16 != 0, let link = span?.link, link >= 0 {
            attributes[.link] = String(cString: readmd_link(doc, Int(link)))
            attributes[.foregroundColor] = Theme.color(.link)
        }

        if flags & 32 != 0, let image = span?.image, image >= 0 {
            appendImage(String(cString: readmd_link(doc, Int(image))), alt: text, attributes: attributes)
        } else {
            out.append(NSAttributedString(string: text, attributes: attributes))
        }
    }

    // MARK: - Pictures

    /// Pictures written into the file, or in local files: never from the web.
    private func picture(_ source: String) -> NSImage? {
        if source.hasPrefix("data:") {
            guard let comma = source.firstIndex(of: ","), source[..<comma].hasSuffix(";base64"),
                  let data = Data(base64Encoded: String(source[source.index(after: comma)...]),
                                  options: .ignoreUnknownCharacters) else { return nil }
            return NSImage(data: data)
        }
        guard let folder = folder, let url = localFile(source, in: folder) else { return nil }
        if folderOnly {
            // Judged by where the file really is, so neither "../" nor a link leads out.
            let inside = folder.resolvingSymlinksInPath().path + "/"
            let real = url.resolvingSymlinksInPath()
            let size = (try? real.resourceValues(forKeys: [.fileSizeKey]))?.fileSize ?? Int.max
            guard real.path.hasPrefix(inside), size <= 10 * 1024 * 1024 else { return nil }
        }
        let image = NSImage(contentsOf: url)
        if image == nil { missedPicture = true }
        return image
    }

    private func appendImage(_ source: String, alt: String, attributes: [NSAttributedString.Key: Any]) {
        guard let image = picture(source), image.size.width > 0 else {
            var muted = attributes
            muted[.foregroundColor] = Theme.color(.muted)
            out.append(NSAttributedString(string: alt.isEmpty ? "[image]" : "[\(alt)]", attributes: muted))
            return
        }
        let widest = min(metric(.maxContentWidth) - 4 * metric(.pageMargin), pictureLimit)
        let ratio = min(scale, widest / image.size.width)
        let attachment = NSTextAttachment()
        attachment.image = image
        attachment.bounds = CGRect(x: 0, y: 0, width: image.size.width * ratio, height: image.size.height * ratio)
        let picture = NSMutableAttributedString(attachment: attachment)
        picture.addAttributes(attributes, range: NSRange(location: 0, length: picture.length))
        out.append(picture)
    }

    private func localFile(_ source: String, in folder: URL) -> URL? {
        if source.contains("://") || source.hasPrefix("//") { return nil }
        let path = source.removingPercentEncoding ?? source
        return path.hasPrefix("/") ? URL(fileURLWithPath: path) : folder.appendingPathComponent(path)
    }
}
