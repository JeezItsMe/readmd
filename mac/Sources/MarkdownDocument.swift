// ReadMD for macOS: one open file and its window.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

let maximumFileSize = 50 * 1024 * 1024

@objc(MarkdownDocument)
final class MarkdownDocument: NSDocument, NSTextViewDelegate {
    private var data = Data()
    private var anchors: [String: Int] = [:]
    private var reader: ReaderView?
    private var watcher: Timer?
    private var stamp: (Date, Int)?

    override class var autosavesInPlace: Bool { false }

    override func read(from data: Data, ofType typeName: String) throws {
        guard data.count <= maximumFileSize else {
            throw NSError(domain: NSCocoaErrorDomain, code: NSFileReadTooLargeError)
        }
        self.data = data
    }

    override func makeWindowControllers() {
        let frame = NSRect(x: 0, y: 0, width: 920, height: 720)
        let window = NSWindow(contentRect: frame,
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.minSize = NSSize(width: 360, height: 240)
        window.tabbingMode = .disallowed  // one file per window
        window.center()

        let scroll = NSScrollView(frame: frame)
        scroll.hasVerticalScroller = true
        scroll.autoresizingMask = [.width, .height]
        let view = ReaderView.make(width: scroll.contentSize.width)
        view.delegate = self
        scroll.documentView = view
        window.contentView = scroll
        window.initialFirstResponder = view
        reader = view

        let controller = NSWindowController(window: window)
        controller.shouldCascadeWindows = true
        addWindowController(controller)
        render()

        watcher = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            self?.reloadIfChanged()
        }
        stamp = fileStamp()
    }

    override func close() {
        watcher?.invalidate()
        watcher = nil
        super.close()
    }

    func render() {
        guard let view = reader else { return }
        let folder = fileURL?.deletingLastPathComponent()
        guard let result = Renderer.render(data, folder: folder, scale: Settings.zoom) else { return }
        anchors = result.anchors
        view.show(result.text)
    }

    /// Renders again and stays at the same place in the document.
    func renderKeepingPlace() {
        guard let view = reader, let scroll = view.enclosingScrollView else { return }
        let origin = scroll.contentView.bounds.origin
        render()
        if let container = view.textContainer {
            view.layoutManager?.ensureLayout(forBoundingRect: NSRect(x: 0, y: 0, width: view.bounds.width,
                                                                     height: origin.y + scroll.contentSize.height),
                                             in: container)
        }
        view.sizeToFit()
        view.scroll(origin)
    }

    // MARK: - Reload

    private func fileStamp() -> (Date, Int)? {
        guard let path = fileURL?.path,
              let info = try? FileManager.default.attributesOfItem(atPath: path),
              let date = info[.modificationDate] as? Date, let size = info[.size] as? Int else { return nil }
        return (date, size)
    }

    /// Looks by name, so editors that save by renaming work too.
    private func reloadIfChanged() {
        guard let now = fileStamp() else { return }
        if let before = stamp, before == now { return }
        reload(nil)
    }

    @objc func reload(_ sender: Any?) {
        guard let url = fileURL, let now = fileStamp(), now.1 <= maximumFileSize,
              let fresh = try? Data(contentsOf: url) else { return }
        stamp = now
        data = fresh
        renderKeepingPlace()
    }

    // MARK: - Links

    func textView(_ textView: NSTextView, clickedOnLink link: Any, at charIndex: Int) -> Bool {
        guard let target = link as? String else { return true }
        if target.hasPrefix("#") {
            let anchor = String(target.dropFirst()).removingPercentEncoding ?? ""
            if let position = anchors[anchor.lowercased()] { scroll(to: position) }
            return true
        }
        if let url = URL(string: target), let scheme = url.scheme?.lowercased() {
            if scheme == "http" || scheme == "https" || scheme == "mailto" { NSWorkspace.shared.open(url) }
            return true  // other schemes are refused
        }
        // A relative link to another Markdown file opens here; other files are refused.
        let path = String(target.prefix { $0 != "#" }).removingPercentEncoding ?? target
        let extensions = ["md", "markdown", "mdown", "mkd", "mkdn"]
        if let folder = fileURL?.deletingLastPathComponent(),
           extensions.contains((path as NSString).pathExtension.lowercased()) {
            NSDocumentController.shared.openDocument(withContentsOf: folder.appendingPathComponent(path),
                                                     display: true) { _, _, error in
                if error != nil { NSSound.beep() }
            }
        }
        return true
    }

    private func scroll(to position: Int) {
        guard let view = reader, let layout = view.layoutManager, let container = view.textContainer else { return }
        layout.ensureLayout(forCharacterRange: NSRange(location: 0, length: position + 1))
        let glyphs = layout.glyphRange(forCharacterRange: NSRange(location: position, length: 1),
                                       actualCharacterRange: nil)
        let rect = layout.boundingRect(forGlyphRange: glyphs, in: container)
        view.scroll(NSPoint(x: 0, y: rect.minY))
    }

    // MARK: - Print (also gives "Save as PDF")

    override func printOperation(withSettings settings: [NSPrintInfo.AttributeKey: Any]) throws -> NSPrintOperation {
        let info = printInfo.copy() as! NSPrintInfo
        info.dictionary().addEntries(from: settings)
        info.horizontalPagination = .fit
        info.verticalPagination = .automatic
        info.isVerticallyCentered = false
        let width = info.paperSize.width - info.leftMargin - info.rightMargin

        let page = ReaderView.make(width: width)
        page.appearance = NSAppearance(named: .aqua)  // paper is white
        let folder = fileURL?.deletingLastPathComponent()
        if let result = Renderer.render(data, folder: folder, scale: 0.75) { page.show(result.text) }
        if let container = page.textContainer { page.layoutManager?.ensureLayout(for: container) }
        page.sizeToFit()
        return NSPrintOperation(view: page, printInfo: info)
    }
}
