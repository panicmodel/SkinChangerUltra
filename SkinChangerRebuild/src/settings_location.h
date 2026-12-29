#pragma once
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace skinchanger {

// Favorites, hotkey and configs live in the folder above the versioned
// package-<version> folders, so a new bundle version does not reset them.
// On first use, files found only in package folders are copied (the originals
// stay where they are); the most recently written copy of each wins.
inline std::string settings_dir(const std::string& package_root, std::vector<std::string>& errors) {
    namespace fs = std::filesystem;
    const fs::path stable = fs::path(package_root).parent_path();
    std::vector<fs::path> packages;
    std::error_code ec;
    for (fs::directory_iterator it(stable, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (it->is_directory(type_ec) && it->path().filename().string().rfind("package-", 0) == 0)
            packages.push_back(it->path());
    }
    const auto newest = [&](const char* name) {
        fs::path best;
        fs::file_time_type best_time{};
        for (const auto& package : packages) {
            std::error_code item_ec;
            const auto candidate = package / name;
            const auto time = fs::last_write_time(candidate, item_ec);
            if (!item_ec && (best.empty() || time > best_time)) { best = candidate; best_time = time; }
        }
        return best;
    };
    for (const char* name : {"favorites.cfg", "menu_key.cfg"}) {
        std::error_code item_ec;
        if (fs::exists(stable / name, item_ec)) continue;
        const auto source = newest(name);
        if (!source.empty() && !fs::copy_file(source, stable / name, item_ec))
            errors.push_back(std::string("migrar ") + name + ": " + item_ec.message());
    }
    std::error_code configs_ec;
    if (!fs::exists(stable / "configs", configs_ec)) {
        const auto source = newest("configs");
        if (!source.empty()) {
            fs::copy(source, stable / "configs", fs::copy_options::recursive, configs_ec);
            if (configs_ec) errors.push_back("migrar configs: " + configs_ec.message());
        }
    }
    return stable.string();
}

} // namespace skinchanger
