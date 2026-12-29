// language: C++, file: ui.h
// Menu layer. Structure mirrors the shipped render path:
//   FUN_14003fc20  outer window, header band, logo, footer stack
//   FUN_14003f0f0  tab carousel: 8 weapon silhouettes on 735-wide pages
//   FUN_14003d4b0  weapon body: 58px rows, 110px thumb, right pane
//   FUN_14003bb50  112px cards, 3 per row
//   FUN_14003eae0  character body
//   FUN_14003c760  melee body
#pragma once
#include <string>
#include <vector>
#include <unordered_set>
#ifndef SKINCHANGER_CATALOG_VIEWER
#include "bridge.h"
#endif

#include "catalog.h"
#include "textures.h"

struct ImFont;
struct ID3D11ShaderResourceView;

namespace skinchanger {
namespace ui {

// Runtime state, mirroring DAT_14128e288..DAT_14128eb60.
struct State {
    int   active_tab = 7;
    float tab_scroll = 0.0f;       // DAT_14128e648, eased toward active_tab * 735
    bool  tab_animating = false;   // DAT_14128ebdc

    bool  open = true;             // DAT_140e0f161
    float visible = 0.0f;          // DAT_14128e5cc, 0..1
    float ui_scale = 1.0f;

    int   menu_key = 0x2D;         // Insert, persisted to menu_key.cfg
    bool  unload_requested = false; // DAT_14128e278

    char  weapon_filter[64] = {};  // DAT_14128e5d0
    char  camo_filter[64]   = {};  // DAT_14128e610
    char  skin_filter[64]   = {};
    bool  show_camos = false;

    int   sel_entry[kCategoryCount] = {-1, -1, -1, -1, -1, -1, -1, -1}; // DAT_14128e5a8
    int   sel_card  = 0;
    int   sel_character = 0;
    int   selected_hero = -1;
    bool  settings_open = false;
    bool  favorites_only = false;
    bool  novidades_only = false;
    bool  minimize_requested = false;
    bool  opaque_background = true;
    bool  auto_apply = false;
    bool  artifact_gallery = false;
    bool  elevate_requested = false;
    unsigned long game_pid = 0;
    uint64_t selected_item_id = 0;
    std::string selected_card_key;
    std::string selected_label;
    std::unordered_set<uint64_t> favorites;

    // Configs panel.
    char  config_name[33] = {};
    std::vector<std::string> config_names;
    bool  config_list_stale = true;
    std::string config_message;

    std::string status = "pronto";
};

// Everything the menu draws from. Owned by main.cpp.
struct Context {
    Catalog      catalog;
    State        state;
    TextureCache textures;
    TextureCache catalog_images;
#ifndef SKINCHANGER_CATALOG_VIEWER
    Bridge bridge;
#endif

    ImFont* font_regular  = nullptr;
    ImFont* font_medium   = nullptr;
    ImFont* font_semibold = nullptr;
    ImFont* font_small    = nullptr;
    // Login screen (Poppins at native sizes, so nothing is scaled/blurred).
    ImFont* font_login_title = nullptr;
    ImFont* font_login       = nullptr;
    ImFont* font_login_small = nullptr;

    ID3D11ShaderResourceView* logo = nullptr;      // PNG_140d4b7d0, 100x128
    ID3D11ShaderResourceView* tab_icon[kCategoryCount] = {};  // table 0x14069cca0 +0x18
    float tab_icon_w[kCategoryCount] = {};
    float tab_icon_h[kCategoryCount] = {};

    std::string data_dir;
    std::string root_dir;   // folder holding configs/, set by main.cpp
    ID3D11Device* device = nullptr;
};

void apply_style();
bool init_fonts(Context& ctx, const std::string& assets_dir);
bool init_textures(Context& ctx, const std::string& assets_dir);
void render(Context& ctx, float dt);
void poll_game(Context& ctx);
void shutdown(Context& ctx);

void load_settings(Context& ctx, const std::string& dir);
void save_settings(const Context& ctx, const std::string& dir);

} // namespace ui
} // namespace skinchanger
