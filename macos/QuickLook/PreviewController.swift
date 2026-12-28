// ReadMD for macOS: Quick Look. Pressing Space on a Markdown file in Finder
// shows it formatted, drawn by the same code as the app.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit
import CoreText
import Quartz

@objc(PreviewController)
final class PreviewController: NSViewController, QLPreviewingController, NSTextViewDelegate {
    /// A preview must appear at once and stay small in memory.
    private static let largest = 5 * 1024 * 1024
    private var reader: ReaderView?

    private static let registerFonts: Void = {
        let folder = Bundle(for: PreviewController.self).resourceURL?.appendingPathComponent("Fonts")
        guard let fonts = folder,
              let files = try? FileManager.default.contentsOfDirectory(at: fonts, includingPropertiesForKeys: nil)
        else { return }
        for file in files where file.pathExtension == "ttf" {
            CTFontManagerRegisterFontsForURL(file as CFURL, .process, nil)
        }
    }()

    override func loadView() {
        let scroll = NSScrollView(frame: NSRect(x: 0, y: 0, width: 800, height: 600))
        scroll.hasVerticalScroller = true
        scroll.autoresizingMask = [.width, .height]
        let view = ReaderView.make(width: scroll.contentSize.width)
        view.delegate = self
        scroll.documentView = view
        reader = view
        self.view = scroll
    }

    func preparePreviewOfFile(at url: URL, completionHandler handler: @escaping (Error?) -> Void) {
        _ = PreviewController.registerFonts
        do {
            let size = (try url.resourceValues(forKeys: [.fileSizeKey])).fileSize ?? 0
            guard size <= PreviewController.largest else {
                throw NSError(domain: NSCocoaErrorDomain, code: NSFileReadTooLargeError)
            }
            let data = try Data(contentsOf: url)
            _ = view  // loads it
            // The App Store build may not read other files: their pictures show as descriptions there.
            // Links do nothing in a preview, so folded sections are shown open.
            let folder = url.deletingLastPathComponent()
            var rendered = Renderer.render(data, folder: folder, scale: 1, folderOnly: true)
            if let folds = rendered?.folds, folds.contains(false) {
                rendered = Renderer.render(data, folder: folder, scale: 1, folderOnly: true,
                                           folds: folds.map { _ in true })
            }
            guard let result = rendered else {
                throw NSError(domain: NSCocoaErrorDomain, code: NSFileReadCorruptFileError)
            }
            reader?.show(result.text)
            handler(nil)
        } catch {
            handler(error)
        }
    }

    // A preview is for looking: links do nothing.
    func textView(_ textView: NSTextView, clickedOnLink link: Any, at charIndex: Int) -> Bool { true }
}
