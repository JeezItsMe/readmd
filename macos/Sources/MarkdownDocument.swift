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
    private(set) var folds: [Bool]?  // the reader's choice of open sections

    private var isPlain: Bool { textExtensions.contains(fileURL?.pathExtension.lowercased() ?? "") }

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
        root.onAllow = { [weak self] in
            guard let self = self, let folder = self.fileURL?.deletingLastPathComponent(),
                  FolderAccess.ask(for: folder) else { return }
            self.renderKeepingPlace()
        }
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
        if let folder = folder { _ = FolderAccess.covers(folder) }  // opens a remembered permission
        guard let result = Renderer.render(data, folder: folder, scale: Settings.zoom,
                                           plain: isPlain, folds: folds) else { return }
        folds = result.folds
        anchors = result.anchors
        view.show(result.text)
        root?.offersAccess = result.missedPicture && !(folder.map { FolderAccess.covers($0) } ?? true)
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
        let target = url.deletingLastPathComponent()
        if !FolderAccess.covers(target) && !FileManager.default.isReadableFile(atPath: url.path) {
            _ = FolderAccess.ask(for: target)
        }
        guard let attributes = try? FileManager.default.attributesOfItem(atPath: url.path),
              let size = attributes[.size] as? Int, size <= maximumFileSize,
              let fresh = try? Data(contentsOf: url) else {
            NSSound.beep()
            return false
        }
        data = fresh
        folds = nil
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
        folds = nil
        renderKeepingPlace()
    }

    // MARK: - Links

    func textView(_ textView: NSTextView, clickedOnLink link: Any, at charIndex: Int) -> Bool {
        if let target = link as? String {
            open(link: target, newWindow: NSApp.currentEvent?.modifierFlags.contains(.command) ?? false)
        }
        return true
    }

    private func toggleFold(_ number: Int) {
        guard var open = folds, number >= 1, number <= open.count else { return }
        open[number - 1].toggle()
        folds = open
        renderKeepingPlace()
    }

    func open(link target: String, newWindow: Bool) {
        if target.hasPrefix("readmd:fold:") {  // a <details> summary line
            toggleFold(Int(target.dropFirst(12)) ?? 0)
            return
        }
        if target.hasPrefix("#") {
            let anchor = String(target.dropFirst()).removingPercentEncoding ?? ""
            // The heading may be folded away: open everything and look again.
            if anchors[anchor.lowercased()] == nil, let open = folds, open.contains(false) {
                folds = open.map { _ in true }
                renderKeepingPlace()
            }
            follow(file: nil, anchor: anchor)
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
              readableExtensions.contains((path as NSString).pathExtension.lowercased()) else { return }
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

    /// Page Setup's paper and direction are remembered for every document.
    override func shouldChangePrintInfo(_ newPrintInfo: NSPrintInfo) -> Bool {
        Settings.paper = newPrintInfo.paperSize
        return true
    }

    override func printOperation(withSettings settings: [NSPrintInfo.AttributeKey: Any]) throws -> NSPrintOperation {
        let info = printInfo.copy() as! NSPrintInfo
        info.dictionary().addEntries(from: settings)
        if let paper = Settings.paper { info.paperSize = paper }
        info.horizontalPagination = .fit
        info.verticalPagination = .automatic
        info.isVerticallyCentered = false
        let margin: CGFloat = 20 / 25.4 * 72  // 20 mm, as on Windows
        info.leftMargin = margin
        info.rightMargin = margin
        info.topMargin = margin
        info.bottomMargin = margin
        let width = info.paperSize.width - 2 * margin

        let preparing = data.count > PrintPreparation.longFile ? PrintPreparation() : nil
        defer { preparing?.close() }
        let page = ReaderView.make(width: width)
        page.appearance = NSAppearance(named: .aqua)  // paper is white
        page.pageNumbers = true
        page.layoutManager?.allowsNonContiguousLayout = false  // every page has to be laid out
        info.dictionary()[NSPrintInfo.AttributeKey.headerAndFooter] = true
        let folder = fileURL?.deletingLastPathComponent()
        if let result = Renderer.render(data, folder: folder, scale: 0.75, plain: isPlain, folds: folds,
                                        pictureLimit: width - 24) {  // within the printed column
            page.show(result.text)
        }
        if let layout = page.layoutManager,
           !PrintPreparation.layOut(layout, between: { preparing?.step($0) ?? true }) {
            throw NSError(domain: NSCocoaErrorDomain, code: NSUserCancelledError)  // says nothing
        }
        page.sizeToFit()
        // The system's own panel shows the page count and a preview, and its
        // progress window has Cancel.
        let operation = NSPrintOperation(view: page, printInfo: info)
        // "Save as PDF" offers the job's title as the file's name.
        operation.jobTitle = fileURL?.deletingPathExtension().lastPathComponent ?? displayName
        operation.printPanel.options.insert([.showsPaperSize, .showsOrientation, .showsScaling])
        operation.printPanel.addAccessoryController(PageNumbersChoice())
        return operation
    }
}

/// The "Page numbers" tick box in the Print panel, remembered.
final class PageNumbersChoice: NSViewController, NSPrintPanelAccessorizing {
    @objc dynamic var numbers = Settings.pageNumbers

    override func loadView() {
        title = "ReadMD"
        let box = NSButton(checkboxWithTitle: "Page numbers", target: self, action: #selector(changed(_:)))
        box.state = numbers ? .on : .off
        box.frame = NSRect(x: 20, y: 10, width: 200, height: 22)
        let holder = NSView(frame: NSRect(x: 0, y: 0, width: 260, height: 42))
        holder.addSubview(box)
        view = holder
    }

    @objc private func changed(_ sender: NSButton) {
        Settings.pageNumbers = sender.state == .on
        numbers = sender.state == .on  // tells the panel to redraw its preview
    }

    func localizedSummaryItems() -> [[NSPrintPanel.AccessorySummaryKey: String]] {
        [[.itemName: "Page numbers", .itemDescription: numbers ? "On" : "Off"]]
    }

    func keyPathsForValuesAffectingPreview() -> Set<String> { ["numbers"] }
}
