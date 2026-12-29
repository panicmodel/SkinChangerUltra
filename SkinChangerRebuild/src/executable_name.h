#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <string>

#pragma comment(lib, "bcrypt.lib")

namespace skinchanger {

struct ExecutableName {
    std::wstring path;
    DWORD error = ERROR_SUCCESS;
};

inline ExecutableName rotate_executable_name() {
    wchar_t filename[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, filename, _ARRAYSIZE(filename));
    if (!length || length >= _ARRAYSIZE(filename))
        return {filename, length ? ERROR_INSUFFICIENT_BUFFER : GetLastError()};

    const std::filesystem::path current(filename);
    constexpr wchar_t digits[] = L"0123456789abcdef";
    for (int attempt = 0; attempt < 16; ++attempt) {
        unsigned char random[4] = {};
        if (BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
            return {filename, ERROR_GEN_FAILURE};
        std::wstring name;
        for (const auto byte : random) {
            name += digits[byte >> 4];
            name += digits[byte & 15];
        }
        const auto destination = current.parent_path() / (name + L".exe");
        if (destination == current) continue;
        // A rename removes the previous pathname without copying or overwriting files.
        if (MoveFileExW(current.c_str(), destination.c_str(), 0))
            return {destination.wstring(), ERROR_SUCCESS};
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS)
            return {filename, error};
    }
    return {filename, ERROR_ALREADY_EXISTS};
}

} // namespace skinchanger
