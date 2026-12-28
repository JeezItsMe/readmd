// ReadMD for macOS: the read-only text view that shows a document.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

final class ReaderView: NSTextView {
    /// Built on TextKit 1, which has the text tables and boxes the renderer uses.
    static func make(width: CGFloat) -> ReaderView {
        let storage = NSTextStorage()
        let layout = NSLayoutManager()
        layout.allowsNonContiguousLayout = true  // large files open without laying out every line
        storage.addLayoutManager(layout)
        let container = NSTextContainer(size: NSSize(width: width, height: .greatestFiniteMagnitude))
        container.widthTracksTextView = true
        layout.addTextContainer(container)

        let view = ReaderView(frame: NSRect(x: 0, y: 0, width: width, height: 100), textContainer: container)
        view.isEditable = false
        view.isSelectable = true
        view.isRichText = true
        view.drawsBackground = true
        view.backgroundColor = Theme.color(.background)
        view.isVerticallyResizable = true
        view.isHorizontallyResizable = false
        view.autoresizingMask = [.width]
        view.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: .greatestFiniteMagnitude)
        view.linkTextAttributes = [.cursor: NSCursor.pointingHand]
        view.selectedTextAttributes = [.backgroundColor: Theme.color(.selection)]
        view.usesFindBar = true
        view.isIncrementalSearchingEnabled = true
        view.centreColumn()
        return view
    }

    var onBack: (() -> Void)?
    var onForward: (() -> Void)?

    // Dropped files are for the window (RootView), not for the text.
    override func updateDragTypeRegistration() { unregisterDraggedTypes() }

    // The mouse's side buttons.
    override func otherMouseDown(with event: NSEvent) {
        switch event.buttonNumber {
        case 3: onBack?()
        case 4: onForward?()
        default: super.otherMouseDown(with: event)
        }
    }

    // A trackpad swipe, where the system is set to send one.
    override func swipe(with event: NSEvent) {
        if event.deltaX > 0 { onBack?() } else if event.deltaX < 0 { onForward?() }
    }

    var pageNumbers = false  // set on the copy that is printed

    // The page number, at the bottom right of each printed page, in the
    // footer the print system draws. Resizing the view to draw it by hand
    // would throw the layout away.
    override var pageHeader: NSAttributedString { NSAttributedString(string: "") }

    override var pageFooter: NSAttributedString {
        guard pageNumbers, Settings.pageNumbers, let operation = NSPrintOperation.current else {
            return NSAttributedString(string: "")
        }
        let right = NSMutableParagraphStyle()
        right.alignment = .right
        return NSAttributedString(string: "\(operation.currentPage)", attributes: [
            .font: NSFont.systemFont(ofSize: 9), .foregroundColor: NSColor.gray, .paragraphStyle: right,
        ])
    }

    override func setFrameSize(_ newSize: NSSize) {
        super.setFrameSize(newSize)
        centreColumn()
    }

    /// Keeps the text in a column of readable width in the middle of the window.
    private func centreColumn() {
        let margin = Theme.size(.pageMargin)
        let side = max(margin, (frame.width - Theme.size(.maxContentWidth)) / 2)
        if abs(textContainerInset.width - side) > 0.5 {
            textContainerInset = NSSize(width: side, height: margin)
        }
    }

    func show(_ text: NSAttributedString) {
        textStorage?.setAttributedString(text)
    }
}
