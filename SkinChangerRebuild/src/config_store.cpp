#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "config_store.h"
#include "../third_party/json.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace skinchanger::config {
namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;

constexpr const char* kFormat = "ultra-skin-config";
constexpr int kVersion = 1;
constexpr size_t kMaxFileBytes = 1 << 20;
constexpr size_t kMaxItems = 4096;

void read_bool(const Json& object, const char* key, bool& out) {
    const auto it = object.find(key);
    if (it != object.end() && it->is_boolean()) out = it->get<bool>();
}
bool read_int(const Json& object, const char* key, int low, int high, int& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number_integer()) return false;
    const auto value = it->get<long long>();
    if (value < low || value > high) return false;
    out = static_cast<int>(value);
    return true;
}
} // namespace

bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameLength) return false;
    if (name.front() == ' ' || name.back() == ' ') return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
    });
}

std::string directory(const std::string& root) {
    return (fs::path(root) / "configs").string();
}

std::string path_for(const std::string& root, const std::string& name) {
    return (fs::path(directory(root)) / (name + ".json")).string();
}

std::vector<std::string> list(const std::string& root) {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(directory(root), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != ".json") continue;
        const auto name = it->path().stem().string();
        if (name != kAutosaveName && valid_name(name)) names.push_back(name);
    }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return _stricmp(a.c_str(), b.c_str()) < 0;
    });
    return names;
}

std::string serialize(const Config& config) {
    Json artifacts = Json::object();
    for (const auto& [item, choice] : config.selection.artifacts)
        artifacts[std::to_string(item)] = {
            {"level", choice.level}, {"variant", choice.variant}, {"color", choice.color}};
    const Json root = {
        {"format", kFormat},
        {"version", kVersion},
        {"menu", {
            {"auto_apply", config.menu.auto_apply},
            {"opaque_background", config.menu.opaque_background},
            {"novidades_only", config.menu.novidades_only},
            {"favorites_only", config.menu.favorites_only},
            {"active_tab", config.menu.active_tab}}},
        {"items", config.selection.items},
        {"artifacts", artifacts},
    };
    return root.dump(2) + "\n";
}

bool parse(const std::string& text, int tab_count, Config& config, std::string& error) {
    const auto root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) { error = "arquivo nao e JSON valido"; return false; }
    if (root.value("format", std::string()) != kFormat) { error = "nao e uma config deste aplicativo"; return false; }
    int version = 0;
    if (!read_int(root, "version", 1, kVersion, version)) { error = "versao de config nao suportada"; return false; }

    Config parsed;
    if (const auto menu = root.find("menu"); menu != root.end() && menu->is_object()) {
        read_bool(*menu, "auto_apply", parsed.menu.auto_apply);
        read_bool(*menu, "opaque_background", parsed.menu.opaque_background);
        read_bool(*menu, "novidades_only", parsed.menu.novidades_only);
        read_bool(*menu, "favorites_only", parsed.menu.favorites_only);
        read_int(*menu, "active_tab", 0, tab_count - 1, parsed.menu.active_tab);
    }
    if (const auto items = root.find("items"); items != root.end()) {
        if (!items->is_array() || items->size() > kMaxItems) { error = "lista de skins invalida"; return false; }
        for (const auto& item : *items) {
            if (!item.is_number_unsigned() || item.get<uint64_t>() == 0) { error = "ID de skin invalido"; return false; }
            parsed.selection.items.push_back(item.get<uint64_t>());
        }
    }
    if (const auto artifacts = root.find("artifacts"); artifacts != root.end()) {
        if (!artifacts->is_object() || artifacts->size() > kMaxItems) { error = "artefatos invalidos"; return false; }
        for (auto it = artifacts->begin(); it != artifacts->end(); ++it) {
            const auto& key = it.key();
            if (key.empty() || key.size() > 20 || key.find_first_not_of("0123456789") != std::string::npos ||
                !it->is_object()) { error = "artefato invalido"; return false; }
            uint64_t item = 0;
            try { item = std::stoull(key); } catch (const std::exception&) { error = "artefato invalido"; return false; }
            ArtifactChoice choice;
            if (!read_int(*it, "level", 1, 1000, choice.level) ||
                !read_int(*it, "variant", 0, 1000, choice.variant) ||
                !read_int(*it, "color", -1, 1 << 30, choice.color)) { error = "artefato invalido"; return false; }
            parsed.selection.artifacts[item] = choice;
        }
    }
    config = std::move(parsed);
    return true;
}

bool write(const std::string& path, const Config& config, std::string& error) {
    const fs::path destination(path);
    std::error_code ec;
    fs::create_directories(destination.parent_path(), ec);
    if (ec) { error = "nao foi possivel criar a pasta configs"; return false; }
    const auto temporary = fs::path(destination.wstring() + L"." +
        std::to_wstring(GetCurrentProcessId()) + L".tmp");
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream << serialize(config);
        stream.close();
        if (!stream) { DeleteFileW(temporary.c_str()); error = "falha ao gravar o arquivo"; return false; }
    }
    if (!MoveFileExW(temporary.c_str(), destination.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        error = "falha ao substituir o arquivo";
        return false;
    }
    return true;
}

bool read(const std::string& path, int tab_count, Config& config, std::string& error) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) { error = "config nao encontrada"; return false; }
    if (size > kMaxFileBytes) { error = "arquivo grande demais"; return false; }
    std::ifstream stream(fs::path(path), std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (!stream && !stream.eof()) { error = "falha ao ler o arquivo"; return false; }
    return parse(text, tab_count, config, error);
}

bool remove(const std::string& root, const std::string& name, std::string& error) {
    if (!valid_name(name)) { error = "nome invalido"; return false; }
    std::error_code ec;
    if (!fs::remove(path_for(root, name), ec) || ec) { error = "config nao encontrada"; return false; }
    return true;
}

} // namespace skinchanger::config
