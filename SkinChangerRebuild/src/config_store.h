// Saved configs: menu preferences plus the chosen skins, as JSON files in
// <root>/configs/<name>.json, where <root> is %LOCALAPPDATA%\UltraSkinChanger.
// <root>/configs/ultima_sessao.json is written on exit and restored on start.
#pragma once
#include "bridge.h"
#include <string>
#include <vector>

namespace skinchanger::config {

struct MenuPrefs {
    bool auto_apply = false;
    bool opaque_background = true;
    bool novidades_only = false;
    bool favorites_only = false;
    int  active_tab = 7;
};

struct Config {
    MenuPrefs menu;
    BridgeSelection selection;
};

constexpr size_t kMaxNameLength = 32;
constexpr const char* kAutosaveName = "ultima_sessao";

// Letters, digits, space, '-' and '_'; 1..32 chars; no leading/trailing space.
bool valid_name(const std::string& name);
std::string directory(const std::string& root);
std::string path_for(const std::string& root, const std::string& name);
// Saved names, sorted, without the autosave entry.
std::vector<std::string> list(const std::string& root);

std::string serialize(const Config& config);
// Returns false and fills error on malformed or foreign content; config is
// only written on success.
bool parse(const std::string& text, int tab_count, Config& config, std::string& error);

bool write(const std::string& path, const Config& config, std::string& error);
bool read(const std::string& path, int tab_count, Config& config, std::string& error);
bool remove(const std::string& root, const std::string& name, std::string& error);

} // namespace skinchanger::config
