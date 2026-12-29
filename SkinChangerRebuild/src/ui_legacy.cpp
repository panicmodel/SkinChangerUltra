// Previous interface retained for comparison; excluded from build.bat.
// Rebuilt menu. Every geometry constant is annotated with the address it came
// from in application.bin so the layout can be re-verified against the original.
//
// The shipped window is a 735x700 rounded panel on a transparent overlay.
// Header band is a rounded 48px rect, the body is a second rounded rect drawn
// at y+60 with half alpha, and the tab carousel rides on top of that: eight
// pages of 735 px, each holding one weapon silhouette + uppercase label.
#include "ui.h"
#include "theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "imgui.h"
#include "imgui_internal.h"

namespace skinchanger {
namespace ui {
namespace {

// ---- constants that only exist inside the render functions ------------------
// 0x14003ffd6..0x140040047: header band height 0x30 and body offset 60.0
constexpr float kHeaderH     = 48.0f;   // theme::kHeaderBandH
constexpr float kBodyOffsetY = 60.0f;   // theme::kBodyTop
constexpr float kBodyAlpha   = 0.5f;    // XMM14 in FUN_14003fc20
constexpr float kFrameRound  = 9.0f;    // 0x41100000 at 0x14004007d
constexpr float kFooterLabelH = 20.0f;  // "Tamanho da interface" line pitch
constexpr float kSearchH      = 40.0f;  // 0x1400405xx: FRAMECHILD inset
constexpr float kRowH         = 58.0f;  // 0x14003b7xx row height
constexpr float kRowThumb     = 110.0f; // 0x14003b7xx thumbnail box
constexpr float kCardH        = 112.0f; // 0x42e00000 in FUN_14003d4b0
constexpr int   kCardsPerRow  = 3;

ImVec4 with_alpha(ImVec4 c, float a) { c.w *= a; return c; }

void separator(float y_pad = 6.0f) {
    ImGui::Dummy(ImVec2(0.0f, y_pad));
    ImGui::PushStyleColor(ImGuiCol_Separator, theme::kColBorder);
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, y_pad));
}

// Rounded plate used behind the rows/cards, drawn through the window list so it
// lands under the content (the original draws it before the widgets).
void plate(ImDrawList* dl, const ImVec2& a, const ImVec2& b, ImU32 col, float round) {
    dl->AddRectFilled(a, b, col, round);
}

// ---------------------------------------------------------------------------
// Tab carousel (FUN_14003f0f0 + the page loop in FUN_14003fc20).
//
// The original hosts eight child pages, each (window_w) wide, and slides the
// whole strip by DAT_14128e648 eased toward (active * window_w). Page i draws
// its icon PNG centred-left and its uppercase label underneath.
// ---------------------------------------------------------------------------
void tab_bar(Context& ctx, float dt) {
    State& st = ctx.state;

    const float target = float(st.active_tab) * theme::kWindowW;
    const float rate   = std::min(1.0f, dt * theme::kTabSlideLerp);
    st.tab_scroll += (target - st.tab_scroll) * rate;
    if (std::fabs(target - st.tab_scroll) < 0.5f) {
        st.tab_scroll = target;
        st.tab_animating = false;
    } else {
        st.tab_animating = true;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 avail  = ImGui::GetContentRegionAvail();

    // Hit-test row: eight equal cells across the window width.
    const float cell = theme::kWindowW / float(theme::kTabCount);
    const float strip_h = 46.0f;      // icon 32 tall + label + padding

    ImGui::InvisibleButton("##tabstrip", ImVec2(theme::kWindowW, strip_h));
    const ImVec2 strip_min = ImGui::GetItemRectMin();
    const bool strip_hovered = ImGui::IsItemHovered();

    dl->PushClipRect(strip_min, ImVec2(strip_min.x + theme::kWindowW, strip_min.y + strip_h), true);

    for (int i = 0; i < theme::kTabCount; ++i) {
        const float page_x = strip_min.x + float(i) * theme::kWindowW - st.tab_scroll;
        // Only the page sitting over the window is on screen at any time.
        if (page_x + theme::kWindowW < strip_min.x - 1.0f) continue;
        if (page_x > strip_min.x + theme::kWindowW + 1.0f) continue;

        const bool active = (i == st.active_tab);
        const float cx = page_x + theme::kWindowW * 0.5f;

        // Hover / select plate: the original lerps a rounded plate toward
        // kColAccent at 0.35 alpha when the page is hot (FUN_14003b320).
        const float cxi = strip_min.x + (float(i) + 0.5f) * cell;
        const bool  hot = strip_hovered && std::fabs(ImGui::GetIO().MousePos.x - cxi) < cell * 0.5f &&
                          ImGui::GetIO().MousePos.y >= strip_min.y &&
                          ImGui::GetIO().MousePos.y < strip_min.y + strip_h;

        if (active || hot) {
            const float a = active ? 0.22f : 0.12f;
            plate(dl, ImVec2(cxi - cell * 0.5f + 10.0f, strip_min.y),
                  ImVec2(cxi + cell * 0.5f - 10.0f, strip_min.y + strip_h),
                  ImGui::GetColorU32(ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                            theme::kColAccent.z, a)), 6.0f);
        }

        // Icon: the shipped tab table's +0x18 entry is a PNG object
        // {ptr,size,w,h}; icons are 64 px tall silhouettes at native aspect.
        const float ih = 26.0f;
        const float iw = ctx.tab_icon_h[i] > 0.0f
                             ? ih * (ctx.tab_icon_w[i] / ctx.tab_icon_h[i]) : ih;
        if (ctx.tab_icon[i]) {
            const ImU32 tint = ImGui::GetColorU32(
                active ? theme::kColAccent : with_alpha(theme::kColTextDim, 1.0f));
            dl->AddImage(reinterpret_cast<ImTextureID>(ctx.tab_icon[i]),
                         ImVec2(cx - iw * 0.5f, strip_min.y + 4.0f),
                         ImVec2(cx + iw * 0.5f, strip_min.y + 4.0f + ih),
                         ImVec2(0, 0), ImVec2(1, 1), tint);
        }

        // Label under the icon, uppercase like DAT_140d4b4a0.
        const char* label = kCategoryUpper[i];
        const ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(cx - ts.x * 0.5f, strip_min.y + 32.0f),
                    ImGui::GetColorU32(active ? theme::kColAccent : theme::kColTextDim), label);

        if (active) {
            dl->AddRectFilled(ImVec2(cx - cell * 0.30f, strip_min.y + strip_h - 2.0f),
                              ImVec2(cx + cell * 0.30f, strip_min.y + strip_h),
                              ImGui::GetColorU32(theme::kColAccent), 1.0f);
        }
    }

    dl->PopClipRect();

    // Click handling uses the same cell math as the hover test.
    if (strip_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const int hit = int((ImGui::GetIO().MousePos.x - strip_min.x) / cell);
        if (hit >= 0 && hit < theme::kTabCount && hit != st.active_tab) {
            st.active_tab = hit;
            st.tab_animating = true;
            st.sel_card = 0;
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + strip_h + 6.0f));
}

// ---------------------------------------------------------------------------
// Weapon list column (FUN_14003d4b0 left side).
// Row: 58 tall, 110-wide thumb, name at x+122, " <dot> Lv N" suffix.
// ---------------------------------------------------------------------------
bool thumbnail(Context& ctx, int index, const ImVec2& a, const ImVec2& b) {
    if (index < 0 || !ImGui::IsRectVisible(a, b)) return false;
    auto& cache = ctx.catalog_images;
    const float w = static_cast<float>(cache.blob_width(index));
    const float h = static_cast<float>(cache.blob_height(index));
    if (w <= 0 || h <= 0) return false;
    auto* texture = cache.blob_texture(index);
    if (!texture) return false;
    const float scale = std::min((b.x - a.x) / w, (b.y - a.y) / h);
    const ImVec2 p(a.x + (b.x - a.x - w * scale) * 0.5f,
                   a.y + (b.y - a.y - h * scale) * 0.5f);
    ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(texture),
        p, ImVec2(p.x + w * scale, p.y + h * scale));
    return true;
}

void weapon_column(Context& ctx, int tab) {
    State& st = ctx.state;
    Catalog& cat = ctx.catalog;

    const auto& pool_all = cat.by_category[tab];
    const auto pool = cat.filter(pool_all, st.weapon_filter);

    // "Armas:%d arma%s nesta categoria"  (DAT_140d4b5d0)
    char head[128];
    std::snprintf(head, sizeof(head), "Armas:%d arma%s nesta categoria",
                  static_cast<int>(pool.size()), pool.size() == 1 ? "" : "s");
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kColTextMuted);
    ImGui::TextUnformatted(head);
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::kColCardBase);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##wsearch", "Buscar skin", st.weapon_filter,
                             sizeof(st.weapon_filter));
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::BeginChild("##weaponlist", ImVec2(0, 0), false);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    for (size_t k = 0; k < pool.size(); ++k) {
        const int idx = pool[k];
        const WeaponEntry& e = cat.entries[idx];
        const bool selected = (st.sel_entry[tab] == idx);

        ImGui::PushID(idx);
        const ImVec2 row_min = ImGui::GetCursorScreenPos();
        const ImVec2 row_size(ImGui::GetContentRegionAvail().x, kRowH);
        const bool hit = ImGui::InvisibleButton("##row", row_size);
        const bool hot = ImGui::IsItemHovered();
        const ImVec2 row_max(row_min.x + row_size.x, row_min.y + row_size.y);

        if (selected || hot) {
            plate(dl, row_min, row_max,
                  ImGui::GetColorU32(ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                            theme::kColAccent.z, selected ? 0.22f : 0.10f)),
                  4.0f);
        }

        // Thumbnail well, 110 wide, inset 10/8 (0x14003b6xx).
        const ImVec2 tmin(row_min.x + 10.0f, row_min.y + 8.0f);
        const ImVec2 tmax(tmin.x + kRowThumb, row_min.y + kRowH - 8.0f);
        plate(dl, tmin, tmax, ImGui::GetColorU32(theme::kColCardBase), 3.0f);
        const auto preview = std::find_if(e.skins.begin(), e.skins.end(),
            [](const SkinItem& skin) { return skin.image_index >= 0; });
        if (preview != e.skins.end()) thumbnail(ctx, preview->image_index, tmin, tmax);

        // Name, then the " Lv N" suffix the original appends at DAT_140d4b590.
        const ImU32 name_col = ImGui::GetColorU32(selected ? theme::kColWhite : theme::kColText);
        dl->AddText(ImVec2(tmin.x + kRowThumb + 12.0f, row_min.y + 16.0f), name_col,
                    e.name.c_str());

        char sub[96];
        if (!e.skins.empty()) {
            const SkinItem& s0 = e.skins.front();
            if (s0.level > 0)
                std::snprintf(sub, sizeof(sub), "%d skin%s  \xc2\xb7  Lv %d",
                              static_cast<int>(e.skins.size()),
                              e.skins.size() == 1 ? "" : "s", s0.level);
            else
                std::snprintf(sub, sizeof(sub), "%d skin%s",
                              static_cast<int>(e.skins.size()),
                              e.skins.size() == 1 ? "" : "s");
        } else {
            std::snprintf(sub, sizeof(sub), "%d camuflagens",
                          static_cast<int>(e.camos.size()));
        }
        dl->AddText(ImVec2(tmin.x + kRowThumb + 12.0f, row_min.y + 34.0f),
                    ImGui::GetColorU32(theme::kColTextDim), sub);

        if (hit) {
            st.sel_entry[tab] = idx;
            st.sel_card = 0;
        }
        ImGui::PopID();
    }

    if (pool.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kColDisabled);
        ImGui::TextUnformatted("Nenhuma skin encontrada.");
        ImGui::PopStyleColor();
    }

    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Card grid (FUN_14003bb50). 3 per row, 112 tall, rounded 3.
// ---------------------------------------------------------------------------
void card_grid(Context& ctx, const std::vector<std::string>& labels,
               const std::vector<int>& images, int* selection) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float avail = ImGui::GetContentRegionAvail().x;
    const float w = (avail - float(kCardsPerRow - 1) * theme::kCardGap) / float(kCardsPerRow);

    for (size_t i = 0; i < labels.size(); ++i) {
        if ((i % kCardsPerRow) != 0) ImGui::SameLine(0.0f, theme::kCardGap);

        ImGui::PushID(static_cast<int>(i));
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const ImVec2 b(a.x + w, a.y + kCardH);
        const bool hit = ImGui::InvisibleButton("##card", ImVec2(w, kCardH));
        const bool hot = ImGui::IsItemHovered();
        const bool sel = (*selection == static_cast<int>(i));

        plate(dl, a, b,
              ImGui::GetColorU32(sel ? ImVec4(theme::kColCardHover.x, theme::kColCardHover.y,
                                              theme::kColCardHover.z, 1.0f)
                                     : ImVec4(theme::kColCardBase.x, theme::kColCardBase.y,
                                              theme::kColCardBase.z, 1.0f)),
              theme::kCardRounding);

        if (sel || hot) {
            dl->AddRect(a, b,
                        ImGui::GetColorU32(ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                                  theme::kColAccent.z, sel ? 0.95f : 0.40f)),
                        theme::kCardRounding, 0, sel ? 2.0f : 1.0f);
        }

        // Label wraps at the card width.
        const bool has_image = i < images.size() && thumbnail(ctx, images[i],
            ImVec2(a.x + 6.0f, a.y + 4.0f), ImVec2(b.x - 6.0f, a.y + 65.0f));
        ImVec2 tp(a.x + theme::kCardPad, a.y + (has_image ? 68.0f : theme::kCardPad));
        const ImVec2 tsz(w - theme::kCardPad * 2.0f, kCardH - theme::kCardPad * 2.0f);
        dl->AddText(nullptr, 0.0f, tp, ImGui::GetColorU32(theme::kColText),
                    labels[i].c_str(), nullptr, tsz.x);

        if (hit) *selection = static_cast<int>(i);
        ImGui::PopID();
    }
}

// ---------------------------------------------------------------------------
// Right pane for a weapon entry (the skins / camos split in FUN_14003d4b0).
// ---------------------------------------------------------------------------
void detail_pane(Context& ctx, int tab) {
    State& st = ctx.state;
    Catalog& cat = ctx.catalog;

    const int idx = st.sel_entry[tab];
    if (idx < 0 || idx >= static_cast<int>(cat.entries.size())) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kColDisabled);
        ImGui::TextUnformatted("Selecione uma arma.");
        ImGui::PopStyleColor();
        return;
    }

    const WeaponEntry& e = cat.entries[idx];

    // The original chooses the mode per weapon: a camo table means camo mode.
    const bool has_camos = !e.camos.empty() || !cat.universal_camos.empty();
    if (has_camos) {
        if (ImGui::RadioButton("Skins", !st.show_camos)) { st.show_camos = false; st.sel_card = 0; }
        ImGui::SameLine();
        if (ImGui::RadioButton("Camuflagens", st.show_camos)) { st.show_camos = true; st.sel_card = 0; }
    }
    const bool camo_mode = has_camos && st.show_camos;

    char head[128];
    if (camo_mode)
        std::snprintf(head, sizeof(head), "%s:%u camuflagens disponiveis",
                      e.name.c_str(),
                      static_cast<unsigned>(e.camos.size() + cat.universal_camos.size()));
    else
        std::snprintf(head, sizeof(head), "%s:%d skins disponiveis",
                      e.name.c_str(), static_cast<int>(e.skins.size()));

    ImGui::PushStyleColor(ImGuiCol_Text, theme::kColTextBright);
    ImGui::TextUnformatted(head);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4.0f));

    ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::kColCardBase);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##fsearch",
                             camo_mode ? "Buscar camuflagem" : "Buscar skin",
                             camo_mode ? st.camo_filter : st.skin_filter, 64);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    std::vector<std::string> labels;
    std::vector<int> images;
    labels.reserve(camo_mode ? e.camos.size() + cat.universal_camos.size() + 1
                             : e.skins.size() + 1);
    labels.emplace_back(camo_mode ? "Sem camo" : "Sem skin");
    images.push_back(-1);
    std::string needle = camo_mode ? st.camo_filter : st.skin_filter;
    std::transform(needle.begin(), needle.end(), needle.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto append = [&](const std::string& name, int image) {
        std::string text = name;
        std::transform(text.begin(), text.end(), text.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (!needle.empty() && text.find(needle) == std::string::npos) return;
        labels.push_back(name);
        images.push_back(image);
    };

    if (camo_mode) {
        for (const auto& c : e.camos) append(c.name, -1);
        for (const auto& c : cat.universal_camos) append(c.name, -1);
    } else {
        for (const auto& s : e.skins) append(s.name, s.image_index);
    }

    ImGui::BeginChild("##cards", ImVec2(0, 0), false);
    card_grid(ctx, labels, images, &st.sel_card);
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Character body (FUN_14003eae0): "Personagens:%d personagens" + 64-stride rows.
// ---------------------------------------------------------------------------
void character_body(Context& ctx) {
    State& st = ctx.state;
    Catalog& cat = ctx.catalog;

    char head[128];
    std::snprintf(head, sizeof(head), "Personagens:%d personagens",
                  static_cast<int>(cat.characters.size()));
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kColTextMuted);
    ImGui::TextUnformatted(head);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 4.0f));

    ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::kColCardBase);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##psearch", "Buscar skin", st.weapon_filter,
                             sizeof(st.weapon_filter));
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.0f));

    ImGui::BeginChild("##chars", ImVec2(0, 0), false);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const std::string needle = [&] {
        std::string s = st.weapon_filter;
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }();

    for (size_t i = 0; i < cat.characters.size(); ++i) {
        const Character& ch = cat.characters[i];
        if (!needle.empty()) {
            std::string n = ch.name;
            std::transform(n.begin(), n.end(), n.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (n.find(needle) == std::string::npos) continue;
        }

        ImGui::PushID(static_cast<int>(i));
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const ImVec2 size(ImGui::GetContentRegionAvail().x, kRowH);
        const bool hit = ImGui::InvisibleButton("##char", size);
        const bool hot = ImGui::IsItemHovered();
        const bool sel = (st.sel_character == static_cast<int>(i));
        const ImVec2 b(a.x + size.x, a.y + size.y);

        if (sel || hot) {
            plate(dl, a, b,
                  ImGui::GetColorU32(ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                            theme::kColAccent.z, sel ? 0.22f : 0.10f)), 4.0f);
        }
        thumbnail(ctx, ch.base_portrait_index, ImVec2(a.x + 6.0f, a.y + 3.0f),
                  ImVec2(a.x + 76.0f, b.y - 3.0f));
        dl->AddText(ImVec2(a.x + 88.0f, a.y + 12.0f),
                    ImGui::GetColorU32(sel ? theme::kColWhite : theme::kColText), ch.name.c_str());
        if (ch.base_portrait_index >= 0)
            dl->AddText(ImVec2(a.x + 88.0f, a.y + 33.0f),
                        ImGui::GetColorU32(theme::kColTextDim), "Retrato base do heroi");
        if (hit) st.sel_character = static_cast<int>(i);
        ImGui::PopID();
    }

    ImGui::EndChild();
}

} // namespace

void apply_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding      = ImVec2(0, 0);
    s.FramePadding       = ImVec2(10, 5);
    s.ItemSpacing        = ImVec2(8, 6);
    s.ItemInnerSpacing   = ImVec2(6, 6);
    s.WindowRounding     = theme::kRoundFrame;
    s.ChildRounding      = 6.0f;
    s.FrameRounding      = 4.0f;
    s.PopupRounding      = 6.0f;
    s.ScrollbarRounding  = 8.0f;
    s.GrabRounding       = 4.0f;
    s.WindowBorderSize   = 0.0f;
    s.ChildBorderSize    = 0.0f;
    s.FrameBorderSize    = 0.0f;
    s.ScrollbarSize      = theme::kScrollbarW;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = theme::kColText;
    c[ImGuiCol_TextDisabled]         = theme::kColDisabled;
    c[ImGuiCol_WindowBg]             = theme::kColBg;
    c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]              = ImVec4(0.1059f, 0.1059f, 0.1255f, 0.98f);
    c[ImGuiCol_Border]               = theme::kColBorder;
    c[ImGuiCol_FrameBg]              = theme::kColCardBase;
    c[ImGuiCol_FrameBgHovered]       = theme::kColCardHover;
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.14f, 0.14f, 0.17f, 1.00f);
    c[ImGuiCol_TitleBg]              = theme::kColBg;
    c[ImGuiCol_TitleBgActive]        = theme::kColBg;
    c[ImGuiCol_Button]               = theme::kColCardBase;
    c[ImGuiCol_ButtonHovered]        = ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                              theme::kColAccent.z, 0.45f);
    c[ImGuiCol_ButtonActive]         = theme::kColAccent;
    c[ImGuiCol_Header]               = ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                              theme::kColAccent.z, 0.22f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                              theme::kColAccent.z, 0.12f);
    c[ImGuiCol_HeaderActive]         = theme::kColAccent;
    c[ImGuiCol_Separator]            = theme::kColBorder;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.24f, 0.24f, 0.28f, 0.85f);
    c[ImGuiCol_ScrollbarGrabHovered] = theme::kColAccent;
    c[ImGuiCol_ScrollbarGrabActive]  = theme::kColAccent;
    c[ImGuiCol_CheckMark]            = theme::kColAccent;
    c[ImGuiCol_SliderGrab]           = theme::kColAccent;
    c[ImGuiCol_SliderGrabActive]     = theme::kColAccent;
    c[ImGuiCol_TextSelectedBg]       = ImVec4(theme::kColAccent.x, theme::kColAccent.y,
                                              theme::kColAccent.z, 0.35f);
}

bool init_fonts(Context& ctx, const std::string& assets_dir) {
    ImGuiIO& io = ImGui::GetIO();

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.PixelSnapH  = false;

    // Poppins Regular / Medium / SemiBold, extracted from the bundle verbatim.
    ctx.font_regular  = io.Fonts->AddFontFromFileTTF((assets_dir + "/poppins_regular.ttf").c_str(),
                                                     16.0f, &cfg);
    ctx.font_medium   = io.Fonts->AddFontFromFileTTF((assets_dir + "/poppins_medium.ttf").c_str(),
                                                     15.0f, &cfg);
    ctx.font_semibold = io.Fonts->AddFontFromFileTTF((assets_dir + "/poppins_semibold.ttf").c_str(),
                                                     18.0f, &cfg);
    ctx.font_small    = io.Fonts->AddFontFromFileTTF((assets_dir + "/poppins_regular.ttf").c_str(),
                                                     13.0f, &cfg);

    if (!ctx.font_regular) {
        ctx.font_regular = io.Fonts->AddFontDefault();
        ctx.font_medium = ctx.font_semibold = ctx.font_small = ctx.font_regular;
    } else {
        if (!ctx.font_medium)   ctx.font_medium = ctx.font_regular;
        if (!ctx.font_semibold) ctx.font_semibold = ctx.font_regular;
        if (!ctx.font_small)    ctx.font_small = ctx.font_regular;
    }
    io.FontDefault = ctx.font_regular;
    return io.Fonts->Build();
}

bool init_textures(Context& ctx, const std::string& assets_dir) {
    if (!ctx.device) return false;
    ctx.textures.init(ctx.device);
    ctx.catalog_images.init(ctx.device);
    if (!ctx.catalog_images.index_png_blob(assets_dir + "/catalog.bin"))
        ctx.state.status = "Catalogo visual: imagens indisponiveis";
    else
        ctx.state.status = "Catalogo visual local";

    ctx.logo = ctx.textures.load_file(assets_dir + "/logo_skull.png");

    // Tab icons are the six silhouette PNGs the shipped tab table points at.
    // SPECIAL and Personagens carry a null icon object in 0x14069cca0, so they
    // are drawn as text-only tabs, exactly as the original does.
    struct IconFile { int tab; const char* file; };
    static const IconFile kIcons[] = {
        {0, "/tab_rifle.png"},
        {1, "/tab_smg.png"},
        {2, "/tab_sniper.png"},
        {3, "/tab_shotgun.png"},
        {4, "/tab_pistol.png"},
        {6, "/tab_melee.png"},
    };

    for (const auto& ic : kIcons) {
        const std::string path = assets_dir + ic.file;
        ctx.tab_icon[ic.tab] = ctx.textures.load_file(path);
        // Read the header back out so the aspect ratio is exact rather than
        // hard-coded per tab.
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "rb") == 0 && f) {
            unsigned char hdr[24] = {};
            if (fread(hdr, 1, sizeof(hdr), f) == sizeof(hdr)) {
                const int w = (hdr[16] << 24) | (hdr[17] << 16) | (hdr[18] << 8) | hdr[19];
                const int h = (hdr[20] << 24) | (hdr[21] << 16) | (hdr[22] << 8) | hdr[23];
                ctx.tab_icon_w[ic.tab] = float(w);
                ctx.tab_icon_h[ic.tab] = float(h);
            }
            fclose(f);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Outer window (FUN_14003fc20).
// ---------------------------------------------------------------------------
void render(Context& ctx, float dt) {
    State& st = ctx.state;

    // DAT_14128e5cc eases toward 1.0 while open, toward 0.0 when closed, at
    // dt * 12.0 (0x14003fc2b).
    const float target = st.open ? 1.0f : 0.0f;
    const float rate   = std::min(1.0f, dt * theme::kAnimLerp);
    st.visible += (target - st.visible) * rate;
    if (!st.open && st.visible < 0.004f) return;

    ImGui::SetNextWindowSize(ImVec2(theme::kWindowW, theme::kWindowH), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f - theme::kWindowW * 0.5f,
                                   ImGui::GetIO().DisplaySize.y * 0.5f - theme::kWindowH * 0.5f),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.0f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, st.visible);
    ImGui::Begin("##skinchanger", nullptr, flags);

    const ImVec2 win  = ImGui::GetWindowPos();
    const ImVec2 wsz  = ImGui::GetWindowSize();

    // ---- backdrop: rounded 9px panel, #0E0E10 at 78% (0x140e1c490) ---------
    ImDrawList* dl = ImGui::GetWindowDrawList();
    plate(dl, win, ImVec2(win.x + wsz.x, win.y + wsz.y),
          ImGui::GetColorU32(with_alpha(theme::kColBg, st.visible)), kFrameRound);
    dl->AddRect(win, ImVec2(win.x + wsz.x, win.y + wsz.y),
                ImGui::GetColorU32(with_alpha(theme::kColBorder, st.visible)),
                kFrameRound, 0, 1.0f);

    // ---- header band: 48 tall, drawn at full body colour (0x14004008c) -----
    {
        const ImVec2 a(win.x, win.y);
        const ImVec2 b(win.x + wsz.x, win.y + kHeaderH);
        plate(dl, a, b, ImGui::GetColorU32(with_alpha(theme::kColCardHover, st.visible)),
              kFrameRound);
        // Square off the bottom corners so it reads as a band, not a pill.
        plate(dl, ImVec2(a.x, b.y - kFrameRound), b,
              ImGui::GetColorU32(with_alpha(theme::kColCardHover, st.visible)), 0.0f);

        // Logo 31.25 x 40 at (+15.625, +33 - 15.625)   (0x140040374..0x140040422)
        const ImVec2 lmin(win.x + theme::kLogoX, win.y + theme::kLogoY);
        const ImVec2 lmax(lmin.x + theme::kLogoW, lmin.y + theme::kLogoH);
        if (ctx.logo) {
            dl->AddImage(reinterpret_cast<ImTextureID>(ctx.logo), lmin, lmax,
                         ImVec2(0, 0), ImVec2(1, 1),
                         ImGui::GetColorU32(with_alpha(theme::kColWhite, st.visible)));
        }

        // "INSERT" badge + product title, both at x+60 (0x1400401ef).
        ImFont* f = ctx.font_semibold;
        dl->AddText(f, f->FontSize,
                    ImVec2(win.x + theme::kHeaderTextX, win.y + 12.0f - 2.0f),
                    ImGui::GetColorU32(theme::kColAccent), "INSERT");
        dl->AddText(f, f->FontSize,
                    ImVec2(win.x + theme::kHeaderTextX + 58.0f, win.y + 12.0f - 2.0f),
                    ImGui::GetColorU32(with_alpha(theme::kColTextBright, st.visible)),
                    "Skin changer para Blood Strike");

        // Close glyph (DAT_140d4b754) at the top-right of the band.
        const char* close = "\xc3\x97";
        const ImVec2 csz = ImGui::CalcTextSize(close);
        const ImVec2 cpos(win.x + wsz.x - 18.0f - csz.x, win.y + 14.0f);
        dl->AddText(cpos, ImGui::GetColorU32(theme::kColTextDim), close);

        ImGui::SetCursorScreenPos(ImVec2(win.x + 18.0f, win.y + 14.0f));
        ImGui::InvisibleButton("##close", ImVec2(wsz.x - 36.0f, kHeaderH - 20.0f),
                              ImGuiButtonFlags_MouseButtonLeft);
        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            // Only the exact close glyph area is clickable; the rest drags.
            if (ImGui::GetIO().MousePos.x > win.x + wsz.x - 40.0f) st.open = false;
        }
    }

    // ---- tab carousel -----------------------------------------------------
    ImGui::SetCursorScreenPos(ImVec2(win.x + 0.0f, win.y + kHeaderH + 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##tabs", ImVec2(0, 52.0f), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    tab_bar(ctx, dt);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // ---- body plate: y + 60, half alpha (0x14004009c..0x140040147) --------
    {
        const float top = win.y + kBodyOffsetY;
        ImGui::SetCursorScreenPos(ImVec2(win.x + 10.0f, top + 4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
        ImGui::BeginChild("FRAMECHILD",
                          ImVec2(wsz.x - 20.0f, wsz.y - kBodyOffsetY - theme::kFooterOffsetY),
                          false, ImGuiWindowFlags_NoScrollbar);
        plate(ImGui::GetWindowDrawList(),
              ImVec2(win.x + 10.0f, top),
              ImVec2(win.x + wsz.x - 10.0f, win.y + wsz.y - theme::kFooterOffsetY + 4.0f),
              ImGui::GetColorU32(with_alpha(theme::kColPanel, kBodyAlpha * st.visible)), 6.0f);

        if (st.active_tab == static_cast<int>(Category::Character)) {
            character_body(ctx);
        } else {
            ImGui::Columns(2, nullptr, false);
            ImGui::SetColumnWidth(0, 268.0f);
            weapon_column(ctx, st.active_tab);
            ImGui::NextColumn();
            detail_pane(ctx, st.active_tab);
            ImGui::Columns(1);
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }

    // ---- footer: 85 tall block at the bottom (0x14004075c) ---------------
    {
        const float y = win.y + wsz.y - theme::kFooterOffsetY;
        plate(dl, ImVec2(win.x, y), ImVec2(win.x + wsz.x, win.y + wsz.y),
              ImGui::GetColorU32(with_alpha(theme::kColCardBase, 0.85f * st.visible)),
              kFrameRound);
        plate(dl, ImVec2(win.x, y), ImVec2(win.x + wsz.x, y + kFrameRound),
              ImGui::GetColorU32(with_alpha(theme::kColCardBase, 0.85f * st.visible)), 0.0f);

        // status line: "INSERT  <status>"  (DAT_140d4b73c + DAT_140d4b520 area)
        ImGui::SetCursorScreenPos(ImVec2(win.x + 16.0f, y + 10.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kColTextMuted);
        ImGui::Text("INSERT   %s", st.status.c_str());
        ImGui::PopStyleColor();

        // scale readout: "Tamanho da interface: %d%%"   (0x140d4b758)
        ImGui::SetCursorScreenPos(ImVec2(win.x + 16.0f, y + 30.0f));
        char scale_txt[64];
        std::snprintf(scale_txt, sizeof(scale_txt), "Tamanho da interface: %d%%",
                      static_cast<int>(st.ui_scale * 100.0f + 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kColTextDim);
        ImGui::TextUnformatted(scale_txt);
        ImGui::PopStyleColor();

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, theme::kFooterPadding);

        // "-  Diminuir" / "+  Aumentar" at 36 tall, 46..150 percent clamp.
        ImGui::SetCursorScreenPos(ImVec2(win.x + 16.0f, y + 48.0f));
        if (ImGui::Button("-  Diminuir", ImVec2(118.0f, theme::kFooterSmallH)))
            st.ui_scale = std::max(0.46f, st.ui_scale - 0.10f);
        ImGui::SameLine(0.0f, 8.0f);
        if (ImGui::Button("+  Aumentar", ImVec2(118.0f, theme::kFooterSmallH)))
            st.ui_scale = std::min(1.50f, st.ui_scale + 0.10f);

        // "Fechar" and the accent "UNLOAD" on the right (DAT_140d4b7a4 / b7b0).
        const float right = win.x + wsz.x - 16.0f;
        ImGui::SetCursorScreenPos(ImVec2(right - 214.0f, y + 44.0f));
        if (ImGui::Button("Fechar", ImVec2(100.0f, theme::kFooterButtonH))) st.open = false;
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kColAccent);
        if (ImGui::Button("UNLOAD", ImVec2(106.0f, theme::kFooterButtonH)))
            st.unload_requested = true;
        ImGui::PopStyleColor();

        ImGui::PopStyleVar();
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

void load_settings(Context& ctx, const std::string& dir) {
    if (std::ifstream f(dir + "/menu_key.cfg"); f) {
        int k = 0;
        if (f >> k) ctx.state.menu_key = k;
    }
    if (std::ifstream g(dir + "/ui_scale.cfg"); g) {
        float s = 1.0f;
        if (g >> s) ctx.state.ui_scale = std::clamp(s, 0.46f, 1.50f);
    }
}

void save_settings(const Context& ctx, const std::string& dir) {
    if (std::ofstream f(dir + "/menu_key.cfg"); f) f << ctx.state.menu_key << "\n";
    if (std::ofstream g(dir + "/ui_scale.cfg"); g) g << ctx.state.ui_scale << "\n";
}

void shutdown(Context& ctx) {
    ctx.textures.shutdown();
    ctx.catalog_images.shutdown();
    ctx.logo = nullptr;
    for (auto& ic : ctx.tab_icon) ic = nullptr;
}

} // namespace ui
} // namespace skinchanger
