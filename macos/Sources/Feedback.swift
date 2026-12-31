// ReadMD for macOS: crash reports, problem reports and feedback, as on Windows.
// The user writes a comment, sees the details that go with it (which cannot be
// changed) and chooses how it goes. Nothing leaves the Mac unless they press a
// button. Sending happens in the background: the window never freezes.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

private let address = "hello@readmd.org"
private let server = URL(string: "https://report.readmd.org")!  // server/report/worker.js
private let longestComment = 3000  // with the details it fits the server's limit
private let reportsKept = 5

enum ReportKind: String {
    case crash, problem, feedback

    var subject: String {
        switch self {
        case .crash: return "ReadMD \(appVersion) crash report"
        case .problem: return "ReadMD \(appVersion) problem report"
        case .feedback: return "ReadMD \(appVersion) feedback"
        }
    }
}

let appVersion = Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "0.0.0"

// MARK: - Sending

private final class NoRedirects: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}

/// Posts the text to the report server. Returns at once; `done` is called on the
/// main thread, with true once the server has emailed it on.
func sendReport(_ kind: ReportKind, _ text: String, to base: URL = server, done: @escaping (Bool) -> Void) {
    var parts = URLComponents(url: base.appendingPathComponent("v1/report"), resolvingAgainstBaseURL: false)!
    parts.queryItems = [URLQueryItem(name: "kind", value: kind.rawValue), URLQueryItem(name: "version", value: appVersion)]
    var request = URLRequest(url: parts.url!, timeoutInterval: 15)
    request.httpMethod = "POST"
    request.setValue("text/plain; charset=utf-8", forHTTPHeaderField: "Content-Type")
    request.setValue("ReadMD/\(appVersion)", forHTTPHeaderField: "User-Agent")
    request.httpBody = Data(text.utf8)
    // Ephemeral: no cookies, no cache, nothing kept.
    let session = URLSession(configuration: .ephemeral, delegate: NoRedirects(), delegateQueue: nil)
    session.dataTask(with: request) { _, response, error in
        let sent = error == nil && (response as? HTTPURLResponse)?.statusCode == 200
        if let error = error as NSError? { print("send failed: \(error.domain) \(error.code)") }
        DispatchQueue.main.async { done(sent) }
    }.resume()
    session.finishTasksAndInvalidate()
}

// MARK: - Crash reports

enum CrashReports {
    static var folder: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        return base.appendingPathComponent("ReadMD/Crashes", isDirectory: true)
    }

    /// Versions only: never document text, file names, folder paths or the user name.
    static func system() -> String {
        #if arch(arm64)
        let processor = "Apple silicon"
        #else
        let processor = "Intel"
        #endif
        let os = ProcessInfo.processInfo.operatingSystemVersion
        return "ReadMD \(appVersion), \(processor)\nmacOS \(os.majorVersion).\(os.minorVersion).\(os.patchVersion)\n"
    }

    static func install(in folder: URL) {
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        // ".new" until the user has been asked about it.
        let name = "crash-\(Int(Date().timeIntervalSince1970))-\(getpid()).new.txt"
        readmd_catch_crashes(folder.appendingPathComponent(name).path, system())
    }

    /// Oldest first (the names start with the time).
    static func saved() -> [URL] {
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []
        return files.filter { $0.lastPathComponent.hasPrefix("crash-") }
            .sorted { $0.lastPathComponent < $1.lastPathComponent }
    }

    static func deleteAll() {
        saved().forEach { try? FileManager.default.removeItem(at: $0) }
    }

    /// Asks about a crash from an earlier run, once.
    static func offer() {
        var files = saved()
        while files.count > reportsKept { try? FileManager.default.removeItem(at: files.removeFirst()) }
        var newest: URL?
        for file in files where file.lastPathComponent.hasSuffix(".new.txt") {
            // Marked as asked before asking.
            let seen = folder.appendingPathComponent(String(file.lastPathComponent.dropLast(8)) + ".txt")
            if (try? FileManager.default.moveItem(at: file, to: seen)) != nil { newest = seen }
        }
        guard let report = newest, let details = try? String(contentsOf: report, encoding: .utf8) else { return }
        ReportWindow(kind: .crash, title: "ReadMD crash report",
                     intro: "ReadMD closed unexpectedly last time. Send passes this report to us, to help fix it. "
                        + "Send is anonymous: no name, email address or ID goes with it, and no document text or "
                        + "file names.",
                     question: "What were you doing when it closed? (optional)",
                     details: details, closeTitle: "Don\u{2019}t Send").present()
    }
}

// MARK: - The window

final class ReportWindow: NSWindowController, NSWindowDelegate {
    private static var open: Set<ReportWindow> = []  // keeps each alive while it is in use

    private let kind: ReportKind
    private let question: String
    private let details: String
    private let comment = NSTextView()
    private let status = NSTextField(labelWithString: "")
    private let spinner = NSProgressIndicator()
    private var buttons: [NSButton] = []
    private let sendButton = NSButton(title: "Send", target: nil, action: nil)

    static func sendFeedback() {
        ReportWindow(kind: .feedback, title: "Send Feedback",
                     intro: "Send passes your comment to us, with the details below. Send is anonymous: no name, "
                        + "email address or ID goes with it. If you want a reply, use Open Email instead.",
                     question: "Your comment or suggestion:",
                     details: CrashReports.system(), closeTitle: "Close").present()
    }

    static func reportProblem() {
        let last = CrashReports.saved().last.flatMap { try? String(contentsOf: $0, encoding: .utf8) }
        ReportWindow(kind: .problem, title: "Report a Problem",
                     intro: "Send passes your description to us, with the details below. Send is anonymous: no name, "
                        + "email address or ID goes with it. If you want a reply, use Open Email instead.",
                     question: "What went wrong?", details: last ?? CrashReports.system(),
                     closeTitle: "Close", canDelete: last != nil).present()
    }

    init(kind: ReportKind, title: String, intro: String, question: String, details: String,
         closeTitle: String, canDelete: Bool = false) {
        self.kind = kind
        self.question = question
        self.details = details
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 520, height: 470),
                              styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.title = title
        window.isReleasedWhenClosed = false
        super.init(window: window)
        window.delegate = self

        func button(_ title: String, _ action: Selector) -> NSButton {
            let button = NSButton(title: title, target: self, action: action)
            buttons.append(button)
            return button
        }
        func box(_ text: NSTextView, height: CGFloat, editable: Bool) -> NSScrollView {
            let scroll = NSScrollView(frame: NSRect(x: 0, y: 0, width: 480, height: height))
            scroll.hasVerticalScroller = true
            scroll.borderType = .bezelBorder
            text.frame = NSRect(origin: .zero, size: scroll.contentSize)
            text.autoresizingMask = [.width]
            text.isVerticallyResizable = true
            text.isEditable = editable
            text.isRichText = false
            text.allowsUndo = editable
            text.font = NSFont.systemFont(ofSize: NSFont.systemFontSize)
            text.textContainerInset = NSSize(width: 4, height: 4)
            scroll.documentView = text
            scroll.widthAnchor.constraint(equalToConstant: 480).isActive = true
            scroll.heightAnchor.constraint(equalToConstant: height).isActive = true
            return scroll
        }
        func label(_ text: String) -> NSTextField {
            let label = NSTextField(wrappingLabelWithString: text)
            label.widthAnchor.constraint(equalToConstant: 480).isActive = true
            return label
        }

        let shown = NSTextView()
        shown.string = details

        spinner.style = .spinning
        spinner.controlSize = .small
        spinner.isDisplayedWhenStopped = false
        status.lineBreakMode = .byTruncatingTail
        status.textColor = .secondaryLabelColor

        sendButton.target = self
        sendButton.action = #selector(send(_:))
        sendButton.keyEquivalent = "\r"
        sendButton.keyEquivalentModifierMask = .command  // plain Return is a new line in the comment
        buttons.append(sendButton)
        let close = button(closeTitle, #selector(dismiss(_:)))
        close.keyEquivalent = "\u{1b}"
        var row: [NSView] = [close]
        if canDelete { row.append(button("Delete Saved Reports", #selector(deleteReports(_:)))) }
        let space = NSView()
        space.setContentHuggingPriority(.defaultLow, for: .horizontal)
        row += [space, button("Open Email", #selector(openEmail(_:))), button("Copy", #selector(copyReport(_:))), sendButton]
        let bottom = NSStackView(views: row)
        bottom.widthAnchor.constraint(equalToConstant: 480).isActive = true

        let progress = NSStackView(views: [spinner, status])
        let stack = NSStackView(views: [label(intro), label(question), box(comment, height: 110, editable: true),
                                        label("Sent with it:"), box(shown, height: 130, editable: false),
                                        progress, bottom])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 10
        stack.edgeInsets = NSEdgeInsets(top: 20, left: 20, bottom: 20, right: 20)
        window.contentView = stack
        window.setContentSize(stack.fittingSize)
        window.initialFirstResponder = comment
    }

    required init?(coder: NSCoder) { nil }

    func present() {
        ReportWindow.open.insert(self)
        window?.center()
        showWindow(nil)
        window?.makeFirstResponder(comment)
    }

    func windowWillClose(_ notification: Notification) {
        ReportWindow.open.remove(self)
    }

    private var typed: String { String(comment.string.prefix(longestComment)) }

    /// What goes out: the question, the user's comment, then the details.
    private var wholeText: String { "\(question)\n\(typed)\n\n\(details)" }

    private func busy(_ on: Bool) {
        buttons.forEach { $0.isEnabled = !on || $0.keyEquivalent == "\u{1b}" }  // closing stays possible
        comment.isEditable = !on
        if on { spinner.startAnimation(nil) } else { spinner.stopAnimation(nil) }
    }

    @objc private func send(_ sender: Any?) {
        // Feedback with nothing written would tell us nothing.
        if kind == .feedback && typed.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
            status.stringValue = "Write your comment first."
            return
        }
        busy(true)
        status.stringValue = "Sending\u{2026}"
        // self is held until the answer comes, even if the window has been closed meanwhile.
        sendReport(kind, wholeText) { sent in
            self.busy(false)
            if sent {
                self.status.stringValue = "Sent. Thank you."
                self.sendButton.isEnabled = false
            } else {
                self.status.stringValue = "Could not send. Check your connection, or use Open Email or Copy."
                self.present()  // bring it back with the text, if it was closed
            }
        }
    }

    @objc private func openEmail(_ sender: Any?) {
        var allowed = CharacterSet.alphanumerics
        allowed.insert(charactersIn: "-._~")
        func encode(_ text: String) -> String { text.addingPercentEncoding(withAllowedCharacters: allowed) ?? "" }
        let link = "mailto:\(address)?subject=\(encode(kind.subject))&body=\(encode(wholeText))"
        if let url = URL(string: link), NSWorkspace.shared.open(url) {
            status.stringValue = "Your email program has the text."
        } else {
            status.stringValue = "No email program answered. Use Copy, then send the text to \(address)."
        }
    }

    @objc private func copyReport(_ sender: Any?) {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString("To: \(address)\nSubject: \(kind.subject)\n\n\(wholeText)", forType: .string)
        status.stringValue = "Copied."
    }

    @objc private func deleteReports(_ sender: Any?) {
        CrashReports.deleteAll()
        window?.close()
    }

    @objc private func dismiss(_ sender: Any?) {
        window?.close()
    }
}
