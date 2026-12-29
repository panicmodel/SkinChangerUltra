#pragma once
// "Salvar login": the license key is stored encrypted with DPAPI for the
// current Windows user, so the file is useless on another account or PC.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dpapi.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif

#pragma comment(lib, "crypt32.lib")

namespace skinchanger {

inline std::filesystem::path saved_login_path(const std::string& settings_dir) {
    return std::filesystem::path(settings_dir) / "keyauth-login.dat";
}

inline bool save_license_key(const std::filesystem::path& file, const char* key) {
    const size_t length = key ? std::strlen(key) : 0;
    if (length == 0 || length >= 256) return false;
    static const char kEntropy[] = "UltraSkinChanger.login.v1";
    DATA_BLOB plain{static_cast<DWORD>(length), reinterpret_cast<BYTE*>(const_cast<char*>(key))};
    DATA_BLOB entropy{sizeof(kEntropy) - 1, reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy))};
    DATA_BLOB sealed{};
    if (!CryptProtectData(&plain, L"Ultra login", &entropy, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &sealed))
        return false;
    const auto temp = std::filesystem::path(file).concat(L".tmp");
    bool ok = false;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(sealed.pbData), sealed.cbData);
        ok = static_cast<bool>(out);
    }
    LocalFree(sealed.pbData);
    std::error_code ec;
    if (ok && !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
    if (!ok) { std::filesystem::remove(temp, ec); return false; }
    return true;
}

// Fills out (NUL-terminated) and returns true only for a valid saved key.
inline bool load_license_key(const std::filesystem::path& file, char* out, size_t out_size) {
    if (!out || out_size < 2) return false;
    out[0] = 0;
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size == 0 || size > 8192) return false;
    std::vector<BYTE> bytes(static_cast<size_t>(size));
    {
        std::ifstream in(file, std::ios::binary);
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!in) return false;
    }
    static const char kEntropy[] = "UltraSkinChanger.login.v1";
    DATA_BLOB sealed{static_cast<DWORD>(bytes.size()), bytes.data()};
    DATA_BLOB entropy{sizeof(kEntropy) - 1, reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy))};
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&sealed, nullptr, &entropy, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &plain))
        return false;
    bool ok = plain.cbData > 0 && plain.cbData < out_size &&
              std::memchr(plain.pbData, 0, plain.cbData) == nullptr;
    if (ok) {
        std::memcpy(out, plain.pbData, plain.cbData);
        out[plain.cbData] = 0;
    }
    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return ok;
}

inline void forget_license_key(const std::filesystem::path& file) {
    std::error_code ec;
    std::filesystem::remove(file, ec);
}

} // namespace skinchanger
