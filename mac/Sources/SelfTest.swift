// ReadMD for macOS: checks the GitHub build runs on its Mac, where nobody can
// click. They use a real window that is never put on screen.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

private func openOffscreen(_ path: String) -> MarkdownDocument? {
    let url = URL(fileURLWithPath: path).standardizedFileURL
    guard let data = try? Data(contentsOf: url) else { return nil }
    let document = MarkdownDocument()
    document.fileURL = url
    do { try document.read(from: data, ofType: "net.daringfireball.markdown") } catch { return nil }
    document.makeWindowControllers()
    document.root?.layoutSubtreeIfNeeded()
    return document
}

func windowShot(_ input: String, to output: String, dark: Bool) -> Bool {
    NSApplication.shared.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
    guard let document = openOffscreen(input), let root = document.root,
          let bitmap = root.bitmapImageRepForCachingDisplay(in: root.bounds) else { return false }
    root.cacheDisplay(in: root.bounds, to: bitmap)
    guard let png = bitmap.representation(using: .png, properties: [:]) else { return false }
    return (try? png.write(to: URL(fileURLWithPath: output))) != nil
}

func selfTest(_ input: String) -> Bool {
    guard let document = openOffscreen(input), let root = document.root else {
        print("FAIL: cannot open \(input)")
        return false
    }
    var failures = 0
    func check(_ passed: Bool, _ what: String) {
        print("\(passed ? "ok  " : "FAIL") \(what)")
        if !passed { failures += 1 }
    }
    func name() -> String { document.fileURL?.lastPathComponent ?? "" }
    func y() -> CGFloat { root.scroll.contentView.bounds.origin.y }
    let first = name()

    check(root.panel.headings.count == 4, "contents lists the headings (\(root.panel.headings.count))")
    check(root.panelShown, "contents panel shows in a wide window")
    check(root.panel.selected == 0, "the first heading is marked at the top")
    check(!document.canGoBack && !document.canGoForward, "no history yet")

    document.open(link: "#a-table", newWindow: false)
    let table = y()
    check(table > 0, "a heading link scrolls down")
    check(document.canGoBack, "and can be undone")
    document.goBack(nil)
    check(y() == 0, "back returns to the top")
    document.goForward(nil)
    check(y() == table, "forward returns to the heading")

    document.open(link: "second.md", newWindow: false)
    check(name() == "second.md", "a file link opens in the same window")
    check(root.panel.headings.count == 2, "contents follows the file")
    check(y() == 0, "the new file starts at the top")
    document.goBack(nil)
    check(name() == first && y() == table, "back returns to the first file and place")
    document.goForward(nil)
    check(name() == "second.md", "forward opens the second file again")

    document.open(link: "missing.md", newWindow: false)
    check(name() == "second.md", "a missing file changes nothing")
    document.open(link: "file:///etc/hosts", newWindow: false)
    check(name() == "second.md", "other schemes are refused")

    root.setFrameSize(NSSize(width: 500, height: 700))
    check(!root.panelShown, "no contents panel in a narrow window")
    root.setFrameSize(NSSize(width: 920, height: 700))
    check(root.panelShown, "it comes back when widened")

    document.close()
    return failures == 0
}
