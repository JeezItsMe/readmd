// ReadMD for macOS: application, menus and settings.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

enum Settings {
    static var zoom: CGFloat {
        get {
            let saved = UserDefaults.standard.double(forKey: "zoom")
            return saved == 0 ? 1 : CGFloat(min(max(saved, 0.5), 3))
        }
        set { UserDefaults.standard.set(Double(min(max(newValue, 0.5), 3)), forKey: "zoom") }
    }

    /// 0 follows the system, 1 light, 2 dark.
    static var theme: Int {
        get { UserDefaults.standard.integer(forKey: "theme") }
        set { UserDefaults.standard.set(newValue, forKey: "theme") }
    }

    static var showContents: Bool {
        get { UserDefaults.standard.object(forKey: "contents") as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: "contents") }
    }

    static func applyTheme() {
        switch theme {
        case 1: NSApp.appearance = NSAppearance(named: .aqua)
        case 2: NSApp.appearance = NSAppearance(named: .darkAqua)
        default: NSApp.appearance = nil
        }
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate, NSMenuItemValidation {
    private let recent = NSMenu(title: "Open Recent")

    func applicationWillFinishLaunching(_ notification: Notification) {
        Settings.applyTheme()
        NSApp.mainMenu = makeMenu()
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.activate(ignoringOtherApps: true)
        CrashReports.offer()
    }

    // A reader has nothing to show in an empty window: ask for a file instead.
    func applicationShouldOpenUntitledFile(_ sender: NSApplication) -> Bool { true }

    func applicationOpenUntitledFile(_ sender: NSApplication) -> Bool {
        NSDocumentController.shared.openDocument(nil)
        return true
    }

    // MARK: - Menus

    private func makeMenu() -> NSMenu {
        let main = NSMenu()
        func submenu(_ menu: NSMenu) {
            let item = NSMenuItem()
            item.submenu = menu
            main.addItem(item)
        }
        @discardableResult
        func add(_ menu: NSMenu, _ title: String, _ action: Selector?, _ key: String = "",
                 _ modifiers: NSEvent.ModifierFlags = .command, tag: Int = 0) -> NSMenuItem {
            let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
            item.keyEquivalentModifierMask = modifiers
            item.tag = tag
            menu.addItem(item)
            return item
        }

        let app = NSMenu(title: "ReadMD")
        add(app, "About ReadMD", #selector(NSApplication.orderFrontStandardAboutPanel(_:)))
        app.addItem(.separator())
        add(app, "Hide ReadMD", #selector(NSApplication.hide(_:)), "h")
        add(app, "Hide Others", #selector(NSApplication.hideOtherApplications(_:)), "h", [.command, .option])
        add(app, "Show All", #selector(NSApplication.unhideAllApplications(_:)))
        app.addItem(.separator())
        add(app, "Quit ReadMD", #selector(NSApplication.terminate(_:)), "q")
        submenu(app)

        let file = NSMenu(title: "File")
        add(file, "Open\u{2026}", #selector(NSDocumentController.openDocument(_:)), "o")
        recent.delegate = self
        add(file, "Open Recent", nil).submenu = recent
        file.addItem(.separator())
        add(file, "Close", #selector(NSWindow.performClose(_:)), "w")
        add(file, "Reload", #selector(MarkdownDocument.reload(_:)), "r")
        file.addItem(.separator())
        add(file, "Print\u{2026}", #selector(NSDocument.printDocument(_:)), "p")
        submenu(file)

        let edit = NSMenu(title: "Edit")
        add(edit, "Copy", #selector(NSText.copy(_:)), "c")
        add(edit, "Select All", #selector(NSText.selectAll(_:)), "a")
        edit.addItem(.separator())
        let find = #selector(NSTextView.performTextFinderAction(_:))
        add(edit, "Find\u{2026}", find, "f", tag: NSTextFinder.Action.showFindInterface.rawValue)
        add(edit, "Find Next", find, "g", tag: NSTextFinder.Action.nextMatch.rawValue)
        add(edit, "Find Previous", find, "g", [.command, .shift], tag: NSTextFinder.Action.previousMatch.rawValue)
        submenu(edit)

        let view = NSMenu(title: "View")
        add(view, "Table of Contents", #selector(MarkdownDocument.toggleContents(_:)), "o", [.command, .shift])
        view.addItem(.separator())
        add(view, "Zoom In", #selector(zoomIn(_:)), "+").target = self
        add(view, "Zoom Out", #selector(zoomOut(_:)), "-").target = self
        add(view, "Actual Size", #selector(zoomReset(_:)), "0").target = self
        view.addItem(.separator())
        for (tag, title) in ["Follow System", "Light", "Dark"].enumerated() {
            add(view, title, #selector(chooseTheme(_:)), tag: tag).target = self
        }
        submenu(view)

        let go = NSMenu(title: "Go")
        add(go, "Back", #selector(MarkdownDocument.goBack(_:)), "[")
        add(go, "Forward", #selector(MarkdownDocument.goForward(_:)), "]")
        go.addItem(.separator())
        add(go, "Next Heading", #selector(MarkdownDocument.nextHeading(_:)),
            String(UnicodeScalar(NSDownArrowFunctionKey)!), [.command, .option])
        add(go, "Previous Heading", #selector(MarkdownDocument.previousHeading(_:)),
            String(UnicodeScalar(NSUpArrowFunctionKey)!), [.command, .option])
        submenu(go)

        let window = NSMenu(title: "Window")
        add(window, "Minimize", #selector(NSWindow.performMiniaturize(_:)), "m")
        add(window, "Zoom", #selector(NSWindow.performZoom(_:)))
        submenu(window)
        NSApp.windowsMenu = window

        let help = NSMenu(title: "Help")
        add(help, "Send Feedback\u{2026}", #selector(sendFeedback(_:))).target = self
        add(help, "Report a Problem\u{2026}", #selector(reportProblem(_:))).target = self
        submenu(help)
        NSApp.helpMenu = help
        return main
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        guard menu === recent else { return }
        menu.removeAllItems()
        for url in NSDocumentController.shared.recentDocumentURLs {
            let item = NSMenuItem(title: url.lastPathComponent, action: #selector(openRecent(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = url
            item.toolTip = url.path
            menu.addItem(item)
        }
        menu.addItem(.separator())
        menu.addItem(NSMenuItem(title: "Clear Menu",
                                action: #selector(NSDocumentController.clearRecentDocuments(_:)), keyEquivalent: ""))
    }

    @objc private func openRecent(_ sender: NSMenuItem) {
        guard let url = sender.representedObject as? URL else { return }
        NSDocumentController.shared.openDocument(withContentsOf: url, display: true) { _, _, error in
            if let error = error { NSApp.presentError(error) }
        }
    }

    // MARK: - Help

    @objc private func sendFeedback(_ sender: Any?) { ReportWindow.sendFeedback() }
    @objc private func reportProblem(_ sender: Any?) { ReportWindow.reportProblem() }

    // MARK: - View

    @objc private func zoomIn(_ sender: Any?) { setZoom(Settings.zoom + 0.1) }
    @objc private func zoomOut(_ sender: Any?) { setZoom(Settings.zoom - 0.1) }
    @objc private func zoomReset(_ sender: Any?) { setZoom(1) }

    private func setZoom(_ zoom: CGFloat) {
        Settings.zoom = zoom
        for case let document as MarkdownDocument in NSDocumentController.shared.documents {
            document.renderKeepingPlace()
        }
    }

    @objc private func chooseTheme(_ sender: NSMenuItem) {
        Settings.theme = sender.tag
        Settings.applyTheme()
    }

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        if menuItem.action == #selector(chooseTheme(_:)) {
            menuItem.state = menuItem.tag == Settings.theme ? .on : .off
        }
        return true
    }
}
