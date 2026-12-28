// ReadMD for macOS: one open file and its window.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

let maximumFileSize = 50 * 1024 * 1024

@objc(MarkdownDocument)
final class MarkdownDocument: NSDocument, NSTextViewDelegate {
    private var data = Data()
    private var anchors: [String: Int] = [:]
    private var reader: ReaderView?
    private(set) var root: RootView?
    private var choosing = false  // a jump is under way; leave the panel's mark alone

    /// Where the reader was before following a link.
    private struct Place {
        let url: URL?
        let y: CGFloat
    }
    private var back: [Place] = []
    private var forward: [Place] = []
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

        let root = RootView(frame: frame)
        root.wantsPanel = Settings.showContents
        root.onDrop = { [weak self] urls in self?.openDropped(urls) }
        root.panel.onChoose = { [weak self] row in self?.choose(row) }
        self.root = root

        let scroll = root.scroll
        let view = ReaderView.make(width: scroll.contentSize.width)
        view.delegate = self
        view.onBack = { [weak self] in self?.goBack(nil) }
        view.onForward = { [weak self] in self?.goForward(nil) }
        scroll.documentView = view
        scroll.contentView.postsBoundsChangedNotifications = true
        NotificationCenter.default.addObserver(self, selector: #selector(scrolled(_:)),
                                               name: NSView.boundsDidChangeNotification, object: scroll.contentView)
        window.contentView = root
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
        NotificationCenter.default.removeObserver(self)
        super.close()
    }

    func render() {
        guard let view = reader else { return }
        let folder = fileURL?.deletingLastPathComponent()
        guard let result = Renderer.render(data, folder: folder, scale: Settings.zoom) else { return }
        anchors = result.anchors
        view.show(result.text)
        root?.panel.show(result.headings)
        root?.tile()
        markSection()
    }

    /// Renders again and stays at the same place in the document.
    func renderKeepingPlace() {
        let y = offset
        render()
        move(to: y)
    }

    private var offset: CGFloat { reader?.enclosingScrollView?.contentView.bounds.origin.y ?? 0 }

    private func move(to y: CGFloat) {
        guard let view = reader, let scroll = view.enclosingScrollView, let container = view.textContainer else { return }
        view.layoutManager?.ensureLayout(forBoundingRect: NSRect(x: 0, y: 0, width: view.bounds.width,
                                                                 height: y + scroll.contentSize.height),
                                         in: container)
        view.sizeToFit()
        view.scroll(NSPoint(x: 0, y: y))
        markSection()
    }

    // MARK: - Contents

    @objc private func scrolled(_ note: Notification) {
        if !choosing { markSection() }
    }

    /// Marks the heading of the section at the top of the window.
    private func markSection() {
        guard let view = reader, let panel = root?.panel, let layout = view.layoutManager,
              let container = view.textContainer, layout.numberOfGlyphs > 0 else { return }
        let point = NSPoint(x: 0, y: offset + 24)
        let top = layout.characterIndex(for: point, in: container, fractionOfDistanceBetweenInsertionPoints: nil)
        panel.select(panel.headings.lastIndex { $0.position <= top } ?? (panel.headings.isEmpty ? -1 : 0))
    }

    private func choose(_ row: Int) {
        guard let panel = root?.panel, row >= 0, row < panel.headings.count else { return }
        jump(to: panel.headings[row].position)
        // The last headings cannot reach the top of the window: keep the chosen one marked.
        panel.select(row)
    }

    private func jump(to position: Int) {
        choosing = true
        scroll(to: position)
        choosing = false
        markSection()
    }

    @objc func toggleContents(_ sender: Any?) {
        Settings.showContents.toggle()
        root?.wantsPanel = Settings.showContents
    }

    @objc func nextHeading(_ sender: Any?) { step(1) }
    @objc func previousHeading(_ sender: Any?) { step(-1) }

    private func step(_ by: Int) {
        guard let panel = root?.panel, !panel.headings.isEmpty else { return }
        choose(min(max(panel.selected + by, 0), panel.headings.count - 1))
    }

    // MARK: - Back and forward

    var canGoBack: Bool { !back.isEmpty }
    var canGoForward: Bool { !forward.isEmpty }

    private var here: Place { Place(url: fileURL, y: offset) }

    @objc func goBack(_ sender: Any?) {
        guard let place = back.popLast() else { return }
        let from = here
        if go(to: place) { forward.append(from) }
    }

    @objc func goForward(_ sender: Any?) {
        guard let place = forward.popLast() else { return }
        let from = here
        if go(to: place) { back.append(from) }
    }

    private func go(to place: Place) -> Bool {
        if let url = place.url, url != fileURL, !load(url) { return false }
        move(to: place.y)
        return true
    }

    /// Shows another file in this window.
    private func load(_ url: URL) -> Bool {
        guard let attributes = try? FileManager.default.attributesOfItem(atPath: url.path),
              let size = attributes[.size] as? Int, size <= maximumFileSize,
              let fresh = try? Data(contentsOf: url) else {
            NSSound.beep()
            return false
        }
        data = fresh
        fileURL = url
        stamp = fileStamp()
        windowControllers.forEach { $0.synchronizeWindowTitleWithDocumentName() }
        NSDocumentController.shared.noteNewRecentDocumentURL(url)
        render()
        move(to: 0)
        return true
    }

    /// Follows a link to a heading, a file, or both, and remembers where it was.
    func follow(file: URL?, anchor: String?) {
        let from = here
        if let file = file, file != fileURL, !load(file) { return }
        if let anchor = anchor, let position = anchors[anchor.lowercased()] { jump(to: position) }
        back.append(from)
        forward.removeAll()
    }

    private func openInNewWindow(_ url: URL) {
        NSDocumentController.shared.openDocument(withContentsOf: url, display: true) { _, _, error in
            if error != nil { NSSound.beep() }
        }
    }

    /// The first dropped file opens here; each of the others gets its own window.
    func openDropped(_ urls: [URL]) {
        if let first = urls.first { follow(file: first, anchor: nil) }
        urls.dropFirst().forEach(openInNewWindow)
    }

    override func validateUserInterfaceItem(_ item: NSValidatedUserInterfaceItem) -> Bool {
        switch item.action {
        case #selector(goBack(_:)): return canGoBack
        case #selector(goForward(_:)): return canGoForward
        case #selector(toggleContents(_:)):
            (item as? NSMenuItem)?.state = Settings.showContents ? .on : .off
            return true
        case #selector(reload(_:)), #selector(nextHeading(_:)), #selector(previousHeading(_:)): return true
        default: return super.validateUserInterfaceItem(item)
        }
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
        if let target = link as? String {
            open(link: target, newWindow: NSApp.currentEvent?.modifierFlags.contains(.command) ?? false)
        }
        return true
    }

    func open(link target: String, newWindow: Bool) {
        if target.hasPrefix("#") {
            follow(file: nil, anchor: String(target.dropFirst()).removingPercentEncoding ?? "")
            return
        }
        if let url = URL(string: target), let scheme = url.scheme?.lowercased() {
            if scheme == "http" || scheme == "https" || scheme == "mailto" { NSWorkspace.shared.open(url) }
            return  // other schemes are refused
        }
        // A relative link to another Markdown file opens here; other files are refused.
        let parts = target.split(separator: "#", maxSplits: 1, omittingEmptySubsequences: false).map(String.init)
        let path = parts[0].removingPercentEncoding ?? parts[0]
        guard let folder = fileURL?.deletingLastPathComponent(),
              markdownExtensions.contains((path as NSString).pathExtension.lowercased()) else { return }
        let file = folder.appendingPathComponent(path).standardizedFileURL
        if newWindow {
            openInNewWindow(file)
        } else {
            follow(file: file, anchor: parts.count > 1 ? parts[1].removingPercentEncoding : nil)
        }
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
