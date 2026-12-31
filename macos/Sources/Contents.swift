// ReadMD for macOS: the table of contents panel, and the view that places it
// beside the document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

final class ContentsPanel: NSScrollView, NSTableViewDataSource, NSTableViewDelegate {
    private let table = NSTableView()
    private(set) var headings: [Heading] = []
    var onChoose: ((Int) -> Void)?

    var selected: Int { table.selectedRow }

    init() {
        super.init(frame: .zero)
        let column = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("heading"))
        column.resizingMask = .autoresizingMask
        table.addTableColumn(column)
        table.headerView = nil
        table.rowHeight = 24
        table.columnAutoresizingStyle = .lastColumnOnlyAutoresizingStyle
        table.backgroundColor = Theme.color(.sidebar)
        table.dataSource = self
        table.delegate = self
        table.target = self
        table.action = #selector(clicked)
        table.refusesFirstResponder = true
        documentView = table
        automaticallyAdjustsContentInsets = false
        contentInsets = NSEdgeInsets(top: 10, left: 0, bottom: 10, right: 0)
        hasVerticalScroller = true
        autohidesScrollers = true
        drawsBackground = true
        backgroundColor = Theme.color(.sidebar)
    }

    required init?(coder: NSCoder) { nil }

    func show(_ newHeadings: [Heading]) {
        headings = newHeadings
        table.reloadData()
    }

    /// Marks the section being read. -1 marks none.
    func select(_ row: Int) {
        guard row != table.selectedRow else { return }
        if row < 0 {
            table.deselectAll(nil)
        } else {
            table.selectRowIndexes(IndexSet(integer: row), byExtendingSelection: false)
            table.scrollRowToVisible(row)
        }
    }

    @objc private func clicked() {
        if table.clickedRow >= 0 { onChoose?(table.clickedRow) }
    }

    func tableView(_ tableView: NSTableView, rowViewForRow row: Int) -> NSTableRowView? { ContentsRow() }

    func numberOfRows(in tableView: NSTableView) -> Int { headings.count }

    func tableView(_ tableView: NSTableView, viewFor tableColumn: NSTableColumn?, row: Int) -> NSView? {
        let heading = headings[row]
        let top = headings.map { $0.level }.min() ?? 1
        let style = NSMutableParagraphStyle()
        style.lineBreakMode = .byTruncatingTail
        style.firstLineHeadIndent = CGFloat(heading.level - top) * 14
        let label = NSTextField(labelWithString: "")
        label.attributedStringValue = NSAttributedString(string: heading.title, attributes: [
            .font: Theme.font(size: 13, mono: false, bold: heading.level == top, italic: false),
            .foregroundColor: Theme.color(.text),
            .paragraphStyle: style,
        ])
        label.toolTip = heading.title
        return label
    }
}

/// Marks the current section in the design's own colours, focused or not.
private final class ContentsRow: NSTableRowView {
    override var interiorBackgroundStyle: NSView.BackgroundStyle { .normal }

    override func drawSelection(in dirtyRect: NSRect) {
        Theme.color(.inlineCodeBackground).setFill()
        NSBezierPath(roundedRect: bounds.insetBy(dx: 6, dy: 1), xRadius: 5, yRadius: 5).fill()
    }

    override func drawBackground(in dirtyRect: NSRect) {
        super.drawBackground(in: dirtyRect)
        if isSelected { drawSelection(in: dirtyRect) }
    }
}

/// The window's content: contents panel on the left, document on the right.
/// Also takes files dropped on the window.
final class RootView: NSView {
    static let panelWidth: CGFloat = 230
    static let narrowest: CGFloat = 560  // below this there is no room for the panel

    let panel = ContentsPanel()
    let scroll = NSScrollView()
    var wantsPanel = true { didSet { tile() } }
    var onDrop: (([URL]) -> Void)?
    var onAllow: (() -> Void)?
    /// Offered in the App Store build when pictures beside the file cannot be read.
    private lazy var allow = NSButton(title: "Show the pictures beside this file\u{2026}",
                                      target: self, action: #selector(allowPressed))
    var offersAccess = false { didSet { tile() } }

    @objc private func allowPressed() { onAllow?() }

    override init(frame: NSRect) {
        super.init(frame: frame)
        scroll.hasVerticalScroller = true
        addSubview(scroll)
        addSubview(panel)
        addSubview(allow)
        registerForDraggedTypes([.fileURL])
        tile()
    }

    required init?(coder: NSCoder) { nil }

    var panelShown: Bool { !panel.isHidden }

    func tile() {
        let show = wantsPanel && !panel.headings.isEmpty && bounds.width >= RootView.narrowest
        let left = show ? RootView.panelWidth : 0
        panel.isHidden = !show
        panel.frame = NSRect(x: 0, y: 0, width: RootView.panelWidth, height: bounds.height)
        let bar: CGFloat = offersAccess ? 36 : 0
        allow.isHidden = !offersAccess
        allow.sizeToFit()
        allow.setFrameOrigin(NSPoint(x: left + (bounds.width - left - allow.frame.width) / 2,
                                     y: bounds.height - 18 - allow.frame.height / 2))
        scroll.frame = NSRect(x: left, y: 0, width: bounds.width - left, height: bounds.height - bar)
    }

    override func resizeSubviews(withOldSize oldSize: NSSize) { tile() }

    // MARK: - Drag and drop

    private func droppedFiles(_ sender: NSDraggingInfo) -> [URL] {
        let urls = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self],
                                                         options: [.urlReadingFileURLsOnly: true]) as? [URL] ?? []
        return urls.filter { readableExtensions.contains($0.pathExtension.lowercased()) }
    }

    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        droppedFiles(sender).isEmpty ? [] : .copy
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        let files = droppedFiles(sender)
        if files.isEmpty { return false }
        onDrop?(files)
        return true
    }
}
