#pragma once

#include "resource_ids.h"
#include <windows.h>
#include <string_view>

namespace skinchanger::viewer {

inline std::string_view resource(int id) {
    const HMODULE module = GetModuleHandleW(nullptr);
    const HRSRC entry = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!entry) return {};
    const HGLOBAL bytes = LoadResource(module, entry);
    const auto* data = bytes ? static_cast<const char*>(LockResource(bytes)) : nullptr;
    return data ? std::string_view(data, SizeofResource(module, entry)) : std::string_view{};
}

} // namespace skinchanger::viewer
