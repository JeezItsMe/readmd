// ReadMD for macOS: entry point.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

let application = NSApplication.shared
let arguments = CommandLine.arguments

// "--snapshot in.md out.png [--dark]" draws a document to a picture and exits.
// The GitHub build uses it to show what the app draws, without anyone at a Mac.
if arguments.count >= 4 && arguments[1] == "--snapshot" {
    exit(snapshot(arguments[2], to: arguments[3], dark: arguments.contains("--dark")) ? 0 : 1)
}

// "--window in.md out.png [--dark]" does the same for a whole window.
if arguments.count >= 4 && arguments[1] == "--window" {
    exit(windowShot(arguments[2], to: arguments[3], dark: arguments.contains("--dark")) ? 0 : 1)
}
// "--selftest first.md" follows links and goes back and forward, without a screen.
if arguments.count >= 3 && arguments[1] == "--selftest" {
    exit(selfTest(arguments[2]) ? 0 : 1)
}

// "--quicklook in.md out.png" draws what Finder's preview would show.
if arguments.count >= 4 && arguments[1] == "--quicklook" {
    exit(quickLookShot(arguments[2], to: arguments[3]) ? 0 : 1)
}
// "--printtest in.md out.pdf picture.png" prints without asking.
if arguments.count >= 5 && arguments[1] == "--printtest" {
    exit(printTest(arguments[2], to: arguments[3], picture: arguments[4]) ? 0 : 1)
}
// "--sendtest http://127.0.0.1:port" sends to a stand-in for the report server.
if arguments.count >= 3 && arguments[1] == "--sendtest" {
    exit(sendTest(arguments[2], shot: arguments.count > 3 ? arguments[3] : nil) ? 0 : 1)
}
// "--sandboxtest outside.png http://127.0.0.1:port" checks the App Store build.
if arguments.count >= 4 && arguments[1] == "--sandboxtest" {
    exit(sandboxTest(arguments[2], server: arguments[3]) ? 0 : 1)
}
// "--perftest 1 5" times documents of that many megabytes.
if arguments.count >= 3 && arguments[1] == "--perftest" {
    exit(perfTest(arguments.dropFirst(2).compactMap { Int($0) }) ? 0 : 1)
}
// "--crashtest folder" crashes on purpose, to check what the report holds.
if arguments.count >= 3 && arguments[1] == "--crashtest" {
    CrashReports.install(in: URL(fileURLWithPath: arguments[2]))
    abort()
}

CrashReports.install(in: CrashReports.folder)
let delegate = AppDelegate()
application.delegate = delegate
application.setActivationPolicy(.regular)
application.run()

func snapshot(_ input: String, to output: String, dark: Bool) -> Bool {
    let url = URL(fileURLWithPath: input)
    guard let data = try? Data(contentsOf: url),
          let result = Renderer.render(data, folder: url.deletingLastPathComponent(), scale: 1) else { return false }

    let view = ReaderView.make(width: 900)
    view.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
    view.show(result.text)
    guard let layout = view.layoutManager, let container = view.textContainer else { return false }
    layout.ensureLayout(for: container)
    let height = ceil(layout.usedRect(for: container).height + 2 * view.textContainerInset.height)
    view.setFrameSize(NSSize(width: 900, height: height))

    guard let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return false }
    view.cacheDisplay(in: view.bounds, to: bitmap)
    guard let png = bitmap.representation(using: .png, properties: [:]) else { return false }
    return (try? png.write(to: URL(fileURLWithPath: output))) != nil
}
