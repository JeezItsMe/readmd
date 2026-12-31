// ReadMD for macOS: laying a long file out for printing takes a while, so it is
// done a piece at a time behind a small window with a progress bar and Cancel.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

final class PrintPreparation: NSObject {
    static let longFile = 1024 * 1024  // bytes; shorter files are quick
    private static let piece = 20_000  // characters

    /// Lays the text out, calling `between` after each piece. False if it said stop.
    static func layOut(_ layout: NSLayoutManager, between: (Double) -> Bool) -> Bool {
        let length = layout.textStorage?.length ?? 0
        var done = 0
        while done < length {
            let count = min(piece, length - done)
            layout.ensureLayout(forCharacterRange: NSRange(location: done, length: count))
            done += count
            if !between(Double(done) / Double(length)) { return false }
        }
        return true
    }

    private var cancelled = false
    private let panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 340, height: 100),
                                styleMask: [.titled], backing: .buffered, defer: false)
    private let bar = NSProgressIndicator(frame: NSRect(x: 20, y: 54, width: 300, height: 20))
    private var session: NSApplication.ModalSession?

    override init() {
        super.init()
        panel.title = "Preparing to print\u{2026}"
        panel.isReleasedWhenClosed = false
        bar.isIndeterminate = false
        bar.maxValue = 1
        let button = NSButton(title: "Cancel", target: self, action: #selector(cancel))
        button.keyEquivalent = "\u{1b}"
        button.frame = NSRect(x: 234, y: 12, width: 92, height: 30)
        panel.contentView?.addSubview(bar)
        panel.contentView?.addSubview(button)
        panel.center()
        session = NSApp.beginModalSession(for: panel)
        _ = step(0)
    }

    @objc private func cancel() { cancelled = true }

    /// Shows how far it has got and answers the reader. False once cancelled.
    func step(_ fraction: Double) -> Bool {
        bar.doubleValue = fraction
        if let session = session { _ = NSApp.runModalSession(session) }
        return !cancelled
    }

    func close() {
        if let session = session { NSApp.endModalSession(session) }
        session = nil
        panel.orderOut(nil)
    }
}
