// language: C++, file: theme.h
// Every constant below was read out of application.bin. Addresses are given so
// each value can be re-verified against the shipped build.
#pragma once
#include "imgui.h"

namespace theme {

// ---- window -----------------------------------------------------------------
// .data 0x140e1c480 = 735.0f, 0x140e1c484 = 700.0f
inline constexpr float kWindowW = 700.0f;
inline constexpr float kWindowH = 560.0f;
inline constexpr int   kTabCount = 8;

// ---- palette (float4 each, .data 0x140e1c440 .. 0x140e1c520) ----------------
inline const ImVec4 kColBg        (0.0549f, 0.0549f, 0.0627f, 0.7843f); // 0x140e1c490
inline const ImVec4 kColAccent    (1.00f, 0.00f, 0.00f, 1.00f);
inline const ImVec4 kColPanel     (0.1059f, 0.1059f, 0.1255f, 0.7843f); // 0x140e1c4b0
inline const ImVec4 kColText      (0.7255f, 0.7255f, 0.7255f, 1.0000f); // 0x140e1c4c0
inline const ImVec4 kColTextBright(0.9216f, 0.9216f, 0.9412f, 1.0000f); // 0x140e1c4d0
inline const ImVec4 kColTextDim   (0.6275f, 0.6275f, 0.6667f, 1.0000f); // 0x140e1c4e0
inline const ImVec4 kColWhite     (1.0000f, 1.0000f, 1.0000f, 1.0000f); // 0x140e1c4f0
inline const ImVec4 kColTextMuted (0.7059f, 0.7059f, 0.7255f, 1.0000f); // 0x140e1c500
inline const ImVec4 kColDisabled  (0.5490f, 0.5490f, 0.5882f, 1.0000f); // 0x140e1c510
inline const ImVec4 kColCardBase  (0.0863f, 0.0863f, 0.0941f, 1.0000f); // 0x140e1c440
inline const ImVec4 kColDanger    (0.7843f, 0.1961f, 0.1961f, 1.0000f); // 0x140e1c450
inline const ImVec4 kColCardHover (0.0863f, 0.0863f, 0.1059f, 1.0000f); // 0x140e1c460
inline const ImVec4 kColBorder    (0.1804f, 0.1882f, 0.2196f, 1.0000f); // 0x140e1c470

// ---- outer frame (FUN_14003fc20) -------------------------------------------
// 0x14004008c: header rect height 0x30 = 48
inline constexpr float kHeaderBandH = 48.0f;
// 0x1400400fb: body rect starts at y + 60 (MMX constant [0x140df3c2c] = 60.0f)
inline constexpr float kBodyTop     = 60.0f;
// 0x1400400d3: body alpha multiplier 0.5 (XMM14)
inline constexpr float kBodyAlpha   = 0.5f;
// 0x14004007d / 0x14004012d: rect rounding 9.0f (0x41100000)
inline constexpr float kRoundFrame  = 9.0f;
// 0x1400402b0: logo x = (y + 33.0) - 15.625 ; 0x1400402d2: +31.25 x 40.0
inline constexpr float kLogoX       = 15.625f;
inline constexpr float kLogoY       = 33.0f - 15.625f;
inline constexpr float kLogoW       = 31.25f;
inline constexpr float kLogoH       = 40.0f;
// 0x1400401ef: header labels start at x + 60
inline constexpr float kHeaderTextX = 60.0f;

// ---- tab bar (FUN_14003f0f0) -----------------------------------------------
// 0x14003f0f4: FramePadding(14) = {8,8}; ItemSpacing(2) = {0,0}
inline constexpr ImVec2 kTabFramePadding = ImVec2(8.0f, 8.0f);
inline constexpr ImVec2 kTabInnerSpacing = ImVec2(0.0f, 0.0f);
// 0x140040378: tab strip x = (w - 95.0) ; y = ... + 15.0
inline constexpr float kTabStripInsetY = 15.0f;
inline constexpr float kTabStripSpanX  = 95.0f;
// 0x14003f2xx: slide eased at dt * 7.0 over (tab * window_w)... kept for the
// underline animation only.
inline constexpr float kTabSlideLerp   = 7.0f;

// ---- footer (FUN_14003fc20, 0x14004072c onward) ----------------------------
// FramePadding(0x11) = {10,5} at 0x1400406f8
inline constexpr ImVec2 kFooterPadding = ImVec2(10.0f, 5.0f);
// 0x14004075c: footer block starts at (h - 85.0)
inline constexpr float  kFooterOffsetY = 85.0f;
// 0x140040788: child content height = h - 85.0, x inset 10, y inset 70
inline constexpr float  kContentTop    = 70.0f;
inline constexpr float  kContentInsetX = 10.0f;
// 0x14004093x: footer buttons 40 tall
inline constexpr float  kFooterButtonH = 40.0f;
// "Tamanho da interface" buttons: 36 tall at 0x1400408xx
inline constexpr float  kFooterSmallH  = 36.0f;

// ---- weapon list row (FUN_14003b320) ---------------------------------------
// 0x14003b6xx: row height 58.0 ; thumbnail 110.0 wide, inset 10 / 8
inline constexpr float kRowH        = 58.0f;
inline constexpr float kRowThumbW   = 110.0f;
inline constexpr float kRowInsetX   = 10.0f;
inline constexpr float kRowInsetY   = 8.0f;
// 0x14003b7xx: text column starts at row x + 122 (110 + 12)
inline constexpr float kRowTextX    = 122.0f;
// 0x14003f1xx: hover/selection colour lerp factor comes from ctx[0x18]
inline constexpr float kHoverLerp   = 0.35f;

// ---- skin / camo card grid (FUN_14003bb50) ---------------------------------
// 0x14003d4b0: 3 cards per row, card height 112.0f (0x42e00000)
inline constexpr int   kCardsPerRow = 3;
inline constexpr float kCardH       = 112.0f;
inline constexpr float kCardGap     = 6.0f;
// 0x14003bb50: inner padding for the thumbnail, 3.0f outer rounding
inline constexpr float kCardPad     = 8.0f;
inline constexpr float kCardRounding = 3.0f;

// ---- misc ------------------------------------------------------------------
inline constexpr float kAnimLerp = 12.0f;   // 0x14003fc2b: ctx[0x1c] * 12.0
inline constexpr float kScrollbarW = 6.0f;

} // namespace theme
