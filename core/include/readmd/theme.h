// ReadMD shared core: the design system. One place for every app's colours,
// text sizes and spacing.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
//
// Colours are 0xRRGGBB. Sizes are in each platform's density-independent
// unit (DIP on Windows, sp for text and dp for spacing on Android).
#pragma once

#include <cstdint>

namespace readmd::theme {

enum Color {
    kText,
    kMuted,
    kLink,
    kCodeBg,
    kInlineCodeBg,
    kRule,
    kTableHeadBg,
    kZebra,
    kSelection,
    kCheckBorder,
    kCheckFill,
    kWhite,
    kBackground,
    kSidebar,
    kAccent,       // the brand blue: buttons, switches, selection handles
    kFind,         // every find match
    kFindCurrent,  // the match the reader is on
    kMark,         // ==highlighted== text
    kSynKeyword,   // code colouring
    kSynString,
    kSynComment,
    kSynNumber,
    kColorCount
};

inline constexpr std::uint32_t kLightColors[kColorCount] = {
    0x1F2328, 0x59636E, 0x0969DA, 0xF3F4F6, 0xEAECEF, 0xD1D9E0, 0xF3F4F6, 0xF9FAFB, 0xB4D5FE,
    0x8C959F, 0x0969DA, 0xFFFFFF, 0xFFFFFF, 0xF6F8FA, 0x3451D1, 0xFFF0A6, 0xFFB454,
    0xFFF3A3, 0xCF222E, 0x0A3069, 0x6E7781, 0x0550AE,
};

inline constexpr std::uint32_t kDarkColors[kColorCount] = {
    0xE6EDF3, 0x9198A1, 0x4493F8, 0x161B22, 0x2D333B, 0x3D444D, 0x161B22, 0x12161C, 0x264F78,
    0x6E7681, 0x1F6FEB, 0xFFFFFF, 0x0D1117, 0x010409, 0x6F86F0, 0x5C4B12, 0x9A6700,
    0x6B5A10, 0xFF7B72, 0xA5D6FF, 0x8B949E, 0x79C0FF,
};

enum Size {
    kHeading1,
    kHeading2,
    kHeading3,
    kHeading4,
    kHeading5,
    kHeading6,
    kBodyText,
    kCodeText,
    kLineSpacing,  // multiple of the font's line height
    kPageMargin,
    kBlockGap,
    kCodePadding,
    kQuoteIndent,
    kListIndent,
    kMaxContentWidth,
    kCellPaddingX,
    kCellPaddingY,
    kSizeCount
};

inline constexpr float kSizes[kSizeCount] = {
    30.0f, 24.0f, 20.0f, 17.0f, 16.0f, 15.0f, 16.0f, 14.0f, 1.2f, 20.0f, 12.0f, 12.0f, 18.0f, 22.0f, 860.0f, 10.0f, 6.0f,
};

}  // namespace readmd::theme
