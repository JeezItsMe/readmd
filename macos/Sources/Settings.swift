// ReadMD for macOS: what is remembered between sessions.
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

    static var pageNumbers: Bool {
        get { UserDefaults.standard.object(forKey: "pageNumbers") as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: "pageNumbers") }
    }

    /// The paper chosen in Page Setup.
    static var paper: NSSize? {
        get {
            let saved = UserDefaults.standard.string(forKey: "paper").map { NSSizeFromString($0) }
            return (saved?.width ?? 0) > 100 ? saved : nil
        }
        set { UserDefaults.standard.set(newValue.map { NSStringFromSize($0) }, forKey: "paper") }
    }
}

