// ReadMD for macOS: in the App Store sandbox only the file the reader opened may
// be read. This asks once for its folder, so pictures and linked files beside
// it open, and remembers the answer.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

enum FolderAccess {
    static let sandboxed = ProcessInfo.processInfo.environment["APP_SANDBOX_CONTAINER_ID"] != nil
    private static let key = "folders"
    private static var open: [String] = []  // folders that can be read in this run

    private static var saved: [String: Data] {
        get { UserDefaults.standard.dictionary(forKey: key) as? [String: Data] ?? [:] }
        set { UserDefaults.standard.set(newValue, forKey: key) }
    }

    private static func holds(_ folder: String, _ path: String) -> Bool {
        path == folder || path.hasPrefix(folder.hasSuffix("/") ? folder : folder + "/")
    }

    /// Whether files in this folder can be read, opening a remembered permission if needed.
    static func covers(_ folder: URL) -> Bool {
        if !sandboxed { return true }
        let path = folder.standardizedFileURL.path
        if open.contains(where: { holds($0, path) }) { return true }
        for (allowed, bookmark) in saved where holds(allowed, path) {
            var stale = false
            guard let url = try? URL(resolvingBookmarkData: bookmark, options: .withSecurityScope,
                                     relativeTo: nil, bookmarkDataIsStale: &stale),
                  url.startAccessingSecurityScopedResource() else { continue }
            if stale { remember(url) }
            open.append(allowed)
            return true
        }
        return false
    }

    /// Asks for the folder. True if it can now be read.
    static func ask(for folder: URL) -> Bool {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.directoryURL = folder
        panel.message = "To show pictures and open files beside this document, allow ReadMD to read its folder."
        panel.prompt = "Allow"
        guard panel.runModal() == .OK, let chosen = panel.url else { return false }
        remember(chosen)
        open.append(chosen.standardizedFileURL.path)
        return covers(folder)
    }

    private static func remember(_ url: URL) {
        guard let bookmark = try? url.bookmarkData(options: [.withSecurityScope, .securityScopeAllowOnlyReadAccess],
                                                   includingResourceValuesForKeys: nil, relativeTo: nil) else { return }
        saved[url.standardizedFileURL.path] = bookmark
    }
}
