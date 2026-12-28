// ReadMD for macOS: opening .md files with ReadMD when they are double-clicked.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit
import CoreServices

enum DefaultApp {
    private static let type = "net.daringfireball.markdown" as CFString
    private static var id: String { Bundle.main.bundleIdentifier ?? "org.readmd.ReadMD" }

    static var isDefault: Bool {
        let current = LSCopyDefaultRoleHandlerForContentType(type, .all)?.takeRetainedValue() as String?
        return current?.caseInsensitiveCompare(id) == .orderedSame
    }

    /// Asked once, on the first start where another app opens .md files.
    static func offerOnce() {
        if UserDefaults.standard.bool(forKey: "askedDefault") || isDefault { return }
        UserDefaults.standard.set(true, forKey: "askedDefault")  // before asking
        let alert = NSAlert()
        alert.messageText = "Open .md files with ReadMD?"
        alert.informativeText = "You can also do this later from the File menu."
        alert.addButton(withTitle: "Yes")
        alert.addButton(withTitle: "No")
        if alert.runModal() == .alertFirstButtonReturn { make() }
    }

    static func make() {
        if LSSetDefaultRoleHandlerForContentType(type, .all, id as CFString) == noErr { return }
        let alert = NSAlert()
        alert.messageText = "macOS did not allow the change."
        alert.informativeText = "In Finder, choose a .md file, then File > Get Info > Open with > ReadMD > Change All."
        alert.runModal()
    }
}
