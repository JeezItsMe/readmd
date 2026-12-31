// ReadMD for macOS: checks the GitHub build runs on its Mac, where nobody can
// click. They use a real window that is never put on screen.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit
import PDFKit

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

    // Pictures: written into the file, beside it, and outside its folder.
    let folder = URL(fileURLWithPath: input).standardizedFileURL.deletingLastPathComponent()
    let dot = (try? Data(contentsOf: folder.appendingPathComponent("beside.png")))?.base64EncodedString() ?? ""
    func pictures(_ markdown: String, folderOnly: Bool) -> Int {
        guard let result = Renderer.render(Data(markdown.utf8), folder: folder, scale: 1,
                                           folderOnly: folderOnly) else { return -1 }
        var found = 0
        result.text.enumerateAttribute(.attachment, in: NSRange(location: 0, length: result.text.length)) { value, _, _ in
            if value != nil { found += 1 }
        }
        return found
    }
    let outside = "![o](../../branding/store/1-reading.png)"
    check(pictures("![e](data:image/png;base64,\(dot))", folderOnly: true) == 1, "an embedded picture shows")
    check(pictures("![b](beside.png)", folderOnly: true) == 1, "a picture beside the file shows")
    check(pictures(outside, folderOnly: false) == 1, "the app shows a picture from another folder")
    check(pictures(outside, folderOnly: true) == 0, "Quick Look does not")
    check(pictures("![w](https://example.com/x.png)", folderOnly: false) == 0, "a web picture is never loaded")

    // Windows 1.1.0: the new styles, folded sections and text files.
    func render(_ markdown: String, plain: Bool = false, folds: [Bool]? = nil) -> Rendered {
        Renderer.render(Data(markdown.utf8), folder: folder, scale: 1, plain: plain, folds: folds)!
    }
    func has(_ key: NSAttributedString.Key, _ markdown: String) -> Bool {
        let text = render(markdown).text
        var found = false
        text.enumerateAttribute(key, in: NSRange(location: 0, length: text.length)) { value, _, _ in
            if value != nil { found = true }
        }
        return found
    }
    check(has(.backgroundColor, "==marked=="), "highlight")
    check(has(.baselineOffset, "x^2^") && has(.baselineOffset, "H~2~O"), "superscript and subscript")
    check(has(.underlineStyle, "<u>under</u>"), "an HTML tag")
    check(render(":rocket:").text.string.hasPrefix("\u{1F680}"), "an emoji name")
    check(render("---\ntitle: x\n---\n\nBody").text.string.hasPrefix("title: x"), "front matter is shown")
    let colours = NSMutableSet()
    let code = render("```c\nint a = 1; // note\n```").text
    code.enumerateAttribute(.foregroundColor, in: NSRange(location: 0, length: code.length)) { value, _, _ in
        if let colour = value as? NSColor { colours.add(colour) }
    }
    check(colours.count > 1, "code is coloured")
    let details = "<details>\n<summary>More</summary>\n\nhidden words\n\n</details>"
    let closed = render(details)
    check(closed.folds == [false] && !closed.text.string.contains("hidden words"), "a section starts folded")
    check(render(details, folds: [true]).text.string.contains("hidden words"), "and opens")
    check(render("# not a heading **x**", plain: true).text.string == "# not a heading **x**\n",
          "a text file is shown as typed")
    let old = Renderer.render(Data([0x63, 0x61, 0x66, 0xE9]), folder: nil, scale: 1, plain: true)
    check(old?.text.string == "caf\u{E9}\n", "an old code page is read")

    document.close()
    return failures == 0
}

private func save(_ view: NSView, to output: String) -> Bool {
    guard let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return false }
    view.cacheDisplay(in: view.bounds, to: bitmap)
    guard let png = bitmap.representation(using: .png, properties: [:]) else { return false }
    return (try? png.write(to: URL(fileURLWithPath: output))) != nil
}

func quickLookShot(_ input: String, to output: String) -> Bool {
    NSApplication.shared.appearance = NSAppearance(named: .aqua)
    let preview = PreviewController()
    var failed: Error?
    preview.preparePreviewOfFile(at: URL(fileURLWithPath: input)) { failed = $0 }
    preview.view.layoutSubtreeIfNeeded()
    return failed == nil && save(preview.view, to: output)
}

/// Sends one report and checks that the app goes on running while it travels.
func sendTest(_ base: String, shot: String?) -> Bool {
    guard let url = URL(string: base), url.host == "127.0.0.1" else { return false }
    var result: Bool?
    var ticks = 0
    let timer = Timer.scheduledTimer(withTimeInterval: 0.1, repeats: true) { _ in ticks += 1 }
    let started = Date()
    sendReport(.feedback, "Your comment or suggestion:\nFrom the self-test.\n\n" + CrashReports.system(), to: url) {
        result = $0
    }
    let returned = Date().timeIntervalSince(started)
    while result == nil && Date().timeIntervalSince(started) < 30 {
        RunLoop.main.run(mode: .default, before: Date(timeIntervalSinceNow: 0.05))
    }
    timer.invalidate()
    print("send returned after \(returned)s, answer \(String(describing: result)), \(ticks) ticks while waiting")
    if let output = shot {
        NSApplication.shared.appearance = NSAppearance(named: .aqua)
        ReportWindow.sendFeedback()
        if let view = NSApp.windows.first(where: { $0.title == "Send Feedback" })?.contentView {
            view.layoutSubtreeIfNeeded()
            _ = save(view, to: output)
        }
    }
    return result == true && returned < 0.5 && ticks >= 5  // a busy build machine delays ticks
}

/// Prints to a PDF without asking, and checks the page numbers on it.
func printTest(_ input: String, to output: String, picture: String, atLeast: Int = 2) -> Bool {
    Settings.pageNumbers = true
    defer { Settings.pageNumbers = false }
    guard let document = openOffscreen(input) else { return false }
    let file = URL(fileURLWithPath: output).standardizedFileURL
    let settings: [NSPrintInfo.AttributeKey: Any] = [.jobDisposition: NSPrintInfo.JobDisposition.save,
                                                     .jobSavingURL: file]
    guard let operation = try? document.printOperation(withSettings: settings) else { return false }
    operation.showsPrintPanel = false
    operation.showsProgressPanel = false
    guard operation.run(), let pdf = PDFDocument(url: file) else { return false }
    var numbered = 0
    var written = 0  // pages that hold more than their number
    var all = ""
    for i in 0..<pdf.pageCount {
        let lines = (pdf.page(at: i)?.string ?? "").split(separator: "\n").map { $0.trimmingCharacters(in: .whitespaces) }
        if lines.contains("\(i + 1)") { numbered += 1 }
        if lines.filter({ !$0.isEmpty }).count > 1 { written += 1 }
        all += lines.joined(separator: "\n")
    }
    let complete = all.contains("The footnote text.")
    print("\(pdf.pageCount) pages, \(numbered) numbered, \(written) with text, end reached: \(complete)")
    if let page = pdf.page(at: 0),
       let tiff = page.thumbnail(of: NSSize(width: 900, height: 1200), for: .mediaBox).tiffRepresentation,
       let png = NSBitmapImageRep(data: tiff)?.representation(using: .png, properties: [:]) {
        try? png.write(to: URL(fileURLWithPath: picture))
    }
    return pdf.pageCount >= atLeast && numbered == pdf.pageCount && written == pdf.pageCount
        && (complete || atLeast == 1)
}

/// The App Store build: kept inside its sandbox, and still able to draw, print
/// and send. `outside` is a file it has not been given.
func sandboxTest(_ outside: String, server: String) -> Bool {
    var failures = 0
    func check(_ passed: Bool, _ what: String) {
        print("\(passed ? "ok  " : "FAIL") sandbox: \(what)")
        fflush(stdout)
        if !passed { failures += 1 }
    }
    check(FolderAccess.sandboxed, "the app runs inside it")
    check((try? Data(contentsOf: URL(fileURLWithPath: outside))) == nil, "a file not opened cannot be read")
    check(!FolderAccess.covers(URL(fileURLWithPath: outside).deletingLastPathComponent()), "nor its folder")

    let temp = FileManager.default.temporaryDirectory
    let input = temp.appendingPathComponent("sandbox.md")
    try? "# Sandbox\n\n![beside](\(outside))\n".write(to: input, atomically: true, encoding: .utf8)
    let rendered = (try? Data(contentsOf: input)).flatMap { Renderer.render($0, folder: temp, scale: 1) }
    check(rendered?.missedPicture == true, "a picture it may not read is noticed")

    let pdf = temp.appendingPathComponent("sandbox.pdf")
    check(printTest(input.path, to: pdf.path, picture: temp.appendingPathComponent("page.png").path,
                    atLeast: 1), "it prints to a PDF")
    check(sendTest(server, shot: nil), "it sends a report")
    return failures == 0
}

/// How long long files take to open and to lay out for printing.
func perfTest(_ megabytes: [Int]) -> Bool {
    let paragraph = "## Heading\n\nA line of **bold**, *italic* and `code` text with a [link](#heading) "
        + "and enough further words to wrap onto a second line.\n\n- one\n- two\n\n```c\nint a = 1;\n```\n\n"
    for size in megabytes {
        let text = String(repeating: paragraph, count: size * 1024 * 1024 / paragraph.utf8.count)
        let data = Data(text.utf8)
        var start = Date()
        func lap(_ what: String) {
            print("perf \(size) MB: \(what) \(String(format: "%.1f", -start.timeIntervalSinceNow)) s")
            fflush(stdout)
            start = Date()
        }
        guard let result = Renderer.render(data, folder: nil, scale: 1) else { return false }
        lap("read and styled")
        let view = ReaderView.make(width: 900)
        view.show(result.text)
        if let layout = view.layoutManager, let container = view.textContainer {
            layout.ensureLayout(forBoundingRect: NSRect(x: 0, y: 0, width: 900, height: 900), in: container)
            lap("first screen")
            // The longest piece is how long the window would not answer.
            let printed = ReaderView.make(width: 480)
            printed.layoutManager?.allowsNonContiguousLayout = false
            printed.show(result.text)
            var longest = 0.0
            var last = Date()
            _ = PrintPreparation.layOut(printed.layoutManager!) { _ in
                longest = max(longest, -last.timeIntervalSinceNow)
                last = Date()
                return true
            }
            lap("whole layout, as printing needs")
            print("perf \(size) MB: longest pause \(String(format: "%.2f", longest)) s")
        }
    }
    return true
}
