// ReadMD for macOS: colours and fonts from the shared design system.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
import AppKit

enum Theme {
    // The order of readmd::theme::Color.
    enum Role: Int32 {
        case text, muted, link, codeBackground, inlineCodeBackground, rule, tableHead, zebra
        case selection, checkBorder, checkFill, white, background, sidebar
        case accent, find, findCurrent, mark, keyword, string, comment, number
    }

    // The order of readmd::theme::Size.
    enum Metric: Int32 {
        case heading1, heading2, heading3, heading4, heading5, heading6, body, code
        case lineSpacing, pageMargin, blockGap, codePadding, quoteIndent, listIndent, maxContentWidth
        case cellPaddingX, cellPaddingY
    }

    /// Follows the window's appearance, so switching light and dark needs no re-layout.
    /// One object for each colour and font: the text system compares them, and a
    /// new one for every run makes long files very slow.
    private static var colors: [Role: NSColor] = [:]
    private static var fonts: [String: NSFont] = [:]

    static func color(_ role: Role) -> NSColor {
        if let made = colors[role] { return made }
        let color = NSColor(name: nil) { appearance in
            let dark = appearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
            let rgb = readmd_color(dark ? 1 : 0, role.rawValue)
            return NSColor(srgbRed: CGFloat((rgb >> 16) & 0xFF) / 255,
                           green: CGFloat((rgb >> 8) & 0xFF) / 255,
                           blue: CGFloat(rgb & 0xFF) / 255, alpha: 1)
        }
        colors[role] = color
        return color
    }

    static func size(_ metric: Metric) -> CGFloat { CGFloat(readmd_size(metric.rawValue)) }

    static func font(size: CGFloat, mono: Bool, bold: Bool, italic: Bool) -> NSFont {
        let key = "\(size) \(mono) \(bold) \(italic)"
        if let made = fonts[key] { return made }
        let font = makeFont(size: size, mono: mono, bold: bold, italic: italic)
        fonts[key] = font
        return font
    }

    private static func makeFont(size: CGFloat, mono: Bool, bold: Bool, italic: Bool) -> NSFont {
        let family = mono ? "RedHatMono" : "RedHatText"
        let style = bold ? (italic ? "BoldItalic" : "Bold") : (italic ? "Italic" : "Regular")
        if let font = NSFont(name: "\(family)-\(style)", size: size) { return font }
        var font = mono ? NSFont.monospacedSystemFont(ofSize: size, weight: bold ? .bold : .regular)
                        : NSFont.systemFont(ofSize: size, weight: bold ? .bold : .regular)
        if italic { font = NSFontManager.shared.convert(font, toHaveTrait: .italicFontMask) }
        return font
    }
}
