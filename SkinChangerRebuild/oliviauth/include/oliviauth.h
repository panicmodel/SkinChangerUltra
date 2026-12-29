#pragma once

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "bcrypt.lib")
#endif
#endif

// A silently empty macro here is how a customer ends up with an .exe that has no
// .olvprot section at all and gets refused at upload. _MSC_VER must be tested
// first: clang-cl defines it too and takes the same code path as MSVC.
#if defined(_MSC_VER)
// Do NOT declare the section with `#pragma section(".olvprot", read, execute)`
// here. Declaring it first makes MSVC place the function *bodies* in a second,
// data-flagged `.olvprot` section while only the EH funclets stay in the
// code-flagged one. Both carry the name `.olvprot` and both are executable, so
// Shield (which protects the first `.olvprot` section it finds) would encrypt
// the funclets and ship the function bodies in the clear. `code_seg` on its own
// emits a single executable `.olvprot` section that holds everything and that
// Shield encrypts in full.
//
// MSVC has no macro-level equivalent of GCC's `used`, so only mark functions
// that stay referenced in the final link: /OPT:REF (on in Release) can drop an
// unreferenced marked function and empty the section (protocol 1 then falls back
// to encrypting .text, protocol 2 refuses). Keep a real caller, or add
// `#pragma comment(linker, "/INCLUDE:<decorated name>")` for a function reached
// only dynamically.
#define OLIVIA_SHIELD_PROTECTED __declspec(code_seg(".olvprot")) __declspec(noinline)
#elif defined(__GNUC__)
// `used` keeps the linker from dropping a marked function that is never called;
// without it --gc-sections (GCC/Clang) can leave the section empty. (The MSVC
// branch above has no such attribute — see its note on /OPT:REF.)
#define OLIVIA_SHIELD_PROTECTED \
    __attribute__((section(".olvprot"), noinline, used))
#else
#error "OLIVIA_SHIELD_PROTECTED needs MSVC, clang-cl, GCC or Clang"
#endif

#include <cctype>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <atomic>
#include <array>
#include <condition_variable>
#include <chrono>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

extern "C" int olivia_bound_verify_dll(const char* dll_path, char* error_out, int error_len);

namespace oliviauth {

enum class Mode { Socket, Http };
enum class ErrorDisplay { Silent, Console, Popup, PopupCopyDetails };
enum class OliviaErrorCode {
    None = 0,
    NotInitialized = -1,
    Connection = -2,
    Authentication = -3,
    SessionExpired = -4,
    HWIDMismatch = -5,
    UserBanned = -6,
    SubscriptionExpired = -7,
    VersionMismatch = -8,
    AppDisabled = -9,
    VPNBlocked = -10,
    TwoFactorRequired = -11,
    SSLPinMismatch = -12,
    Crypto = -13,
    InvalidConfig = -14,
    BindingMismatch = -15,
    Internal = -99
};

using CommandHandler = std::function<std::string(const std::string&)>;
using WebmenuConfigHandler = std::function<void(const std::string&)>;

enum class OliviaSecurityEventCode : uint32_t {
    DebugDetected = 0xD0000002,
    TamperedDetected = 0xD0000003,
    PauseDetected = 0xD0000004,
    VmDetected = 0xD0000005,
    CodeInjected = 0xD0000100,
    ModuleLoaded = 0xD0000101
};

struct OliviaSecurityEvent {
    OliviaSecurityEventCode code = OliviaSecurityEventCode::ModuleLoaded;
    std::wstring module_path;
    uintptr_t address = 0;
    uint32_t size = 0;
};

struct OliviaSecurityEventStats {
    uint32_t code_injected = 0;
    uint32_t modules_loaded = 0;
    uint32_t dropped_events = 0;
    uint32_t debug_detected = 0;
    uint32_t tampered_detected = 0;
    uint32_t pause_detected = 0;
    uint32_t vm_detected = 0;
};

using OliviaSecurityEventHandler = std::function<void(const OliviaSecurityEvent&)>;

namespace detail {
inline void secure_zero(void* memory, size_t length);

struct ScopedStringWipe {
    std::string* value;

    explicit ScopedStringWipe(std::string& text) : value(&text) {}
    ScopedStringWipe(const ScopedStringWipe&) = delete;
    ScopedStringWipe& operator=(const ScopedStringWipe&) = delete;
    ~ScopedStringWipe() {
        if (value && !value->empty()) secure_zero(&(*value)[0], value->size());
    }
};
} // namespace detail

class OliviaValue {
public:
    enum class Type { Null, String, Integer, Float, Boolean, Json };

    OliviaValue() = default;
    explicit OliviaValue(const std::string& v, Type t = Type::String) : type_(t), text_(v) {}
    explicit OliviaValue(std::string&& v, Type t = Type::String) : type_(t), text_(v) {
        clear_string(v);
    }
    explicit OliviaValue(const char* v) : type_(Type::String), text_(v ? v : "") {}
    explicit OliviaValue(int64_t v) : type_(Type::Integer), text_(std::to_string(v)) {}
    explicit OliviaValue(double v) : type_(Type::Float), text_(std::to_string(v)) {}
    explicit OliviaValue(bool v) : type_(Type::Boolean), text_(v ? "true" : "false") {}

    OliviaValue(const OliviaValue&) = default;
    OliviaValue(OliviaValue&& other) : type_(other.type_), text_(other.text_) {
        other.clear();
    }
    OliviaValue& operator=(const OliviaValue& other) {
        if (this != &other) {
            std::string replacement = other.text_;
            const Type replacement_type = other.type_;
            clear();
            text_.swap(replacement);
            type_ = replacement_type;
        }
        return *this;
    }
    OliviaValue& operator=(OliviaValue&& other) {
        if (this != &other) {
            std::string replacement = other.text_;
            const Type replacement_type = other.type_;
            clear();
            text_.swap(replacement);
            type_ = replacement_type;
            other.clear();
        }
        return *this;
    }
    ~OliviaValue() { clear(); }

    void clear() noexcept {
        clear_string(text_);
        type_ = Type::Null;
    }

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_string() const { return type_ == Type::String; }
    bool is_int() const { return type_ == Type::Integer; }
    bool is_float() const { return type_ == Type::Float; }
    bool is_bool() const { return type_ == Type::Boolean; }
    bool is_json() const { return type_ == Type::Json; }

    std::string type_name() const {
        switch (type_) {
            case Type::String: return "string";
            case Type::Integer: return "integer";
            case Type::Float: return "float";
            case Type::Boolean: return "boolean";
            case Type::Json: return "json";
            default: return "null";
        }
    }

    std::string as_string() const {
        if (type_ == Type::Boolean) return text_ == "true" ? "true" : "false";
        return text_;
    }
    int64_t as_int() const {
        try { return std::stoll(text_); } catch (...) { return 0; }
    }
    double as_float() const {
        try { return std::stod(text_); } catch (...) { return 0.0; }
    }
    bool as_bool() const {
        return text_ == "true" || text_ == "1";
    }
    std::string as_json() const { return to_json_literal(); }

    template <typename T> T get() const;
    operator std::string() const { return as_string(); }

    static OliviaValue from_json_literal(const std::string& raw) {
        std::string s = trim(raw);
        detail::ScopedStringWipe wipe_s(s);
        if (s.empty() || s == "null") return OliviaValue();
        if (s == "true") return OliviaValue(true);
        if (s == "false") return OliviaValue(false);
        if (s[0] == '"') return OliviaValue(unescape_json_string(s));
        if (s[0] == '{' || s[0] == '[') return OliviaValue(s, Type::Json);
        bool is_float = s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos;
        std::string number = s;
        detail::ScopedStringWipe wipe_number(number);
        try {
            if (is_float) return OliviaValue(std::stod(number));
            return OliviaValue(static_cast<int64_t>(std::stoll(number)));
        } catch (...) {
            return OliviaValue(std::move(number), Type::Json);
        }
    }

    static OliviaValue from_json_literal(const char* raw) {
        std::string input = raw ? raw : "";
        detail::ScopedStringWipe wipe_input(input);
        return from_json_literal(input);
    }

    std::string to_json_literal() const {
        if (type_ == Type::Null) return "null";
        if (type_ == Type::String) return quote_json(text_);
        return text_;
    }

private:
    Type type_ = Type::Null;
    std::string text_;

    static void clear_string(std::string& value) noexcept {
        if (!value.empty()) detail::secure_zero(&value[0], value.size());
        value.clear();
    }

    static std::string trim(const std::string& s) {
        size_t a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        size_t b = s.size();
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }

    static std::string unescape_json_string(const std::string& s) {
        std::string out;
        if (s.size() < 2) return out;
        out.reserve(s.size() - 2);
        for (size_t i = 1; i + 1 < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                char c = s[++i];
                if (c == 'n') out.push_back('\n');
                else if (c == 'r') out.push_back('\r');
                else if (c == 't') out.push_back('\t');
                else out.push_back(c);
            } else {
                out.push_back(s[i]);
            }
        }
        return out;
    }

    static std::string quote_json(const std::string& s) {
        std::string out = "\"";
        for (char c : s) {
            if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(c); }
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else out.push_back(c);
        }
        out.push_back('"');
        return out;
    }
};

template<> inline std::string OliviaValue::get<std::string>() const { return as_string(); }
template<> inline int64_t OliviaValue::get<int64_t>() const { return as_int(); }
template<> inline int OliviaValue::get<int>() const { return static_cast<int>(as_int()); }
template<> inline double OliviaValue::get<double>() const { return as_float(); }
template<> inline bool OliviaValue::get<bool>() const { return as_bool(); }

namespace detail {

using olivia_ctx_t = void*;
using olivia_session_t = void*;
using expired_cb_t = void(*)(void);
using command_cb_t = int(*)(const char*, const char*, char*, int);
using webmenu_config_cb_t = void(*)(const char*);

using fn_init_ex = olivia_ctx_t(*)(const char*, const char*, const char*, const char*, const char*, const char*, const char*, expired_cb_t);
using fn_free = void(*)(olivia_ctx_t);
using fn_license = olivia_session_t(*)(olivia_ctx_t, const char*, const char*);
using fn_login = olivia_session_t(*)(olivia_ctx_t, const char*, const char*, const char*, const char*);
using fn_get_var = int(*)(olivia_session_t, const char*, char*, int);
using fn_get_all = int(*)(olivia_session_t, char*, int);
using fn_get_user_var = int(*)(olivia_session_t, const char*, char*, int);
using fn_get_or_clone_user_var = int(*)(olivia_session_t, const char*, const char*, char*, int);
using fn_set_user_var = int(*)(olivia_session_t, const char*, const char*);
using fn_reset_user_var = int(*)(olivia_session_t, const char*, const char*, char*, int);
using fn_has_sub = int(*)(olivia_session_t, const char*);
using fn_webhook = int(*)(olivia_session_t, const char*, const char*, char*, int);
using fn_webmenu = int(*)(olivia_session_t, const char*);
using fn_session_id = int(*)(olivia_session_t, char*, int);
using fn_webmenu_url = int(*)(olivia_session_t, const char*, const char*, char*, int);
using fn_webmenu_get_config = int(*)(olivia_session_t, char*, int);
using fn_webmenu_start_config_poll = int(*)(olivia_session_t, int, webmenu_config_cb_t);
using fn_webmenu_stop_config_poll = int(*)(olivia_session_t);
using fn_register_command = int(*)(olivia_session_t, const char*, command_cb_t);
using fn_subscribe_commands = int(*)(olivia_session_t);
using fn_set_session_expired = int(*)(olivia_ctx_t, expired_cb_t);
using fn_heartbeat = int(*)(olivia_session_t);
using fn_finalize_session = int(*)(olivia_session_t);
using fn_sub_time = int(*)(olivia_session_t, const char*, char*, int);
using fn_username = int(*)(olivia_session_t, char*, int);
using fn_last_error = const char*(*)(olivia_ctx_t);
using fn_generate_hwid = const char*(*)(void);
using fn_shield_protocol_version = int(*)(void);
using fn_shield_unlock = int(*)(const char*, char*, int);
using fn_shield_heartbeat = int(*)(const char*);
using fn_shield_heartbeat_interval_ms = int(*)(void);
using fn_shield_copy_payload = int(*)(uint8_t*, uint32_t, uint32_t*);
using security_event_cb_t = void(*)(uint32_t, const wchar_t*, uintptr_t, uint32_t, void*);
using fn_shield_set_security_event_callback = int(*)(security_event_cb_t, void*);
using fn_shield_get_security_event_stats = int(*)(uint32_t*, uint32_t*, uint32_t*);
using fn_shield_get_security_event_stats_ex = int(*)(
    uint32_t*, uint32_t*, uint32_t*, uint32_t*, uint32_t*, uint32_t*, uint32_t*);
using fn_shield_stop_security_event_monitor = int(*)(void);

struct Api {
#ifdef _WIN32
    HMODULE dll = nullptr;
#endif
    fn_init_ex init_ex = nullptr;
    fn_free free_ctx = nullptr;
    fn_license license = nullptr;
    fn_login login = nullptr;
    fn_get_var get_var = nullptr;
    fn_get_all get_all = nullptr;
    fn_get_user_var get_user_var = nullptr;
    fn_get_or_clone_user_var get_or_clone_user_var = nullptr;
    fn_set_user_var set_user_var = nullptr;
    fn_reset_user_var reset_user_var = nullptr;
    fn_has_sub has_sub = nullptr;
    fn_webhook webhook = nullptr;
    fn_webmenu webmenu = nullptr;
    fn_session_id session_id = nullptr;
    fn_webmenu_url webmenu_url = nullptr;
    fn_webmenu_get_config webmenu_get_config = nullptr;
    fn_webmenu_start_config_poll webmenu_start_config_poll = nullptr;
    fn_webmenu_stop_config_poll webmenu_stop_config_poll = nullptr;
    fn_register_command register_command = nullptr;
    fn_subscribe_commands subscribe_commands = nullptr;
    fn_set_session_expired set_session_expired = nullptr;
    fn_heartbeat heartbeat = nullptr;
    fn_finalize_session finalize_session = nullptr;
    fn_sub_time sub_time = nullptr;
    fn_username username = nullptr;
    fn_last_error last_error = nullptr;
    fn_generate_hwid generate_hwid = nullptr;
    fn_shield_protocol_version shield_protocol_version = nullptr;
    fn_shield_unlock shield_unlock = nullptr;
    fn_shield_heartbeat shield_heartbeat = nullptr;
    fn_shield_heartbeat_interval_ms shield_heartbeat_interval_ms = nullptr;
    fn_shield_copy_payload shield_copy_payload = nullptr;
    fn_shield_set_security_event_callback shield_set_security_event_callback = nullptr;
    fn_shield_get_security_event_stats shield_get_security_event_stats = nullptr;
    fn_shield_get_security_event_stats_ex shield_get_security_event_stats_ex = nullptr;
    fn_shield_stop_security_event_monitor shield_stop_security_event_monitor = nullptr;
};

inline std::mutex& mutex_ref() { static std::mutex m; return m; }
inline Api& api_ref() { static Api a; return a; }
inline olivia_ctx_t& ctx_ref() { static olivia_ctx_t c = nullptr; return c; }
inline olivia_session_t& session_ref() { static olivia_session_t s = nullptr; return s; }
inline olivia_session_t& v2_heartbeat_handle_ref() {
    static olivia_session_t handle = nullptr;
    return handle;
}
[[noreturn]] inline void fail_v2_session_heartbeat();
inline bool is_active_v2_heartbeat_handle(olivia_session_t handle);
inline std::vector<olivia_session_t>& retired_session_ref() {
    static std::vector<olivia_session_t> sessions;
    return sessions;
}
inline std::string& last_error_ref() { static std::string e; return e; }
inline OliviaErrorCode& last_code_ref() { static OliviaErrorCode c = OliviaErrorCode::None; return c; }
inline ErrorDisplay& display_ref() { static ErrorDisplay d = ErrorDisplay::PopupCopyDetails; return d; }
inline std::string& explicit_dll_path_ref() { static std::string p; return p; }
inline std::string& runtime_directory_ref() { static std::string p; return p; }
inline std::map<std::string, CommandHandler>& command_handlers_ref() { static std::map<std::string, CommandHandler> h; return h; }
inline std::mutex& command_mutex_ref() { static std::mutex m; return m; }
inline std::function<void()>& session_expired_handler_ref() { static std::function<void()> h; return h; }
inline WebmenuConfigHandler& webmenu_config_handler_ref() { static WebmenuConfigHandler h; return h; }
inline OliviaSecurityEventHandler& security_event_handler_ref() { static OliviaSecurityEventHandler h; return h; }

inline std::string directory_of(const std::string& path) {
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

inline std::string join_dll_path(const std::string& dir) {
    if (dir.empty()) return "";
    char last = dir.back();
    return dir + ((last == '\\' || last == '/') ? "" : "\\") + "OliviaAuth.dll";
}

inline std::string exe_directory() {
#ifdef _WIN32
    char path[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    return directory_of(std::string(path, n));
#else
    return "";
#endif
}

inline std::string caller_module_directory() {
#ifdef _WIN32
    HMODULE module = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(&caller_module_directory),
            &module)) {
        char path[MAX_PATH] = {0};
        DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
        if (n > 0) return directory_of(std::string(path, n));
    }
#endif
    return "";
}

inline std::vector<std::string> dll_candidates() {
    std::vector<std::string> out;
    auto push = [&](const std::string& value) {
        if (!value.empty()) out.push_back(value);
    };
    push(explicit_dll_path_ref());
    push(join_dll_path(runtime_directory_ref()));
    push(join_dll_path(caller_module_directory()));
    push(join_dll_path(exe_directory()));
    return out;
}

inline std::string dll_path() {
#ifdef _WIN32
    if (api_ref().dll) {
        char path[MAX_PATH] = {0};
        DWORD n = GetModuleFileNameA(api_ref().dll, path, MAX_PATH);
        if (n > 0) return std::string(path, n);
    }
#endif
    if (!explicit_dll_path_ref().empty()) return explicit_dll_path_ref();
    const auto candidates = dll_candidates();
    return candidates.empty() ? std::string{} : candidates.front();
}

#ifdef _WIN32
inline FARPROC proc(const char* name) {
    return GetProcAddress(api_ref().dll, name);
}
#else
inline void* proc(const char*) {
    return nullptr;
}
#endif

inline int write_c_string(const std::string& value, char* out, int len) {
    if (!out || len <= 0) return -1;
    int n = static_cast<int>(value.size());
    if (n >= len) n = len - 1;
    memcpy(out, value.data(), n);
    out[n] = '\0';
    return n;
}

inline int command_trampoline(const char* command_name, const char* params_json, char* response_json, int response_len) {
    CommandHandler handler;
    const std::string name = command_name ? command_name : "";
    {
        std::lock_guard<std::mutex> lock(command_mutex_ref());
        auto it = command_handlers_ref().find(name);
        if (it != command_handlers_ref().end()) {
            handler = it->second;
        }
    }
    if (!handler) {
        return write_c_string("{}", response_json, response_len);
    }
    try {
        std::string response = handler(params_json ? params_json : "{}");
        if (response.empty()) response = "{}";
        return write_c_string(response, response_json, response_len);
    } catch (...) {
        return write_c_string("{\"ok\":false,\"error\":\"handler_exception\"}", response_json, response_len);
    }
}

inline void webmenu_config_trampoline(const char* values_json) {
    WebmenuConfigHandler handler;
    {
        std::lock_guard<std::mutex> lock(command_mutex_ref());
        handler = webmenu_config_handler_ref();
    }
    if (handler) {
        handler(values_json ? values_json : "{}");
    }
}

inline void session_expired_trampoline() {
    std::function<void()> handler;
    {
        std::lock_guard<std::mutex> lock(command_mutex_ref());
        handler = session_expired_handler_ref();
    }
    if (handler) {
        handler();
    }
}

inline void security_event_trampoline(
    uint32_t event_code,
    const wchar_t* module_path,
    uintptr_t address,
    uint32_t size,
    void*) {
    OliviaSecurityEventHandler handler;
    {
        std::lock_guard<std::mutex> lock(command_mutex_ref());
        handler = security_event_handler_ref();
    }
    if (!handler) return;
    OliviaSecurityEvent event;
    event.code = static_cast<OliviaSecurityEventCode>(event_code);
    event.module_path = module_path ? module_path : L"";
    event.address = address;
    event.size = size;
    try {
        handler(event);
    } catch (...) {
        // Never propagate consumer exceptions across the native callback ABI.
    }
}

inline bool load_api() {
#ifndef _WIN32
    last_error_ref() = "OliviaAuth is Windows-only.";
    last_code_ref() = OliviaErrorCode::InvalidConfig;
    return false;
#else
    Api& api = api_ref();
    if (api.dll) return true;
    std::string bind_errors;
    for (const std::string& path : dll_candidates()) {
        char bind_error[512] = {0};
        if (olivia_bound_verify_dll(path.c_str(), bind_error, sizeof(bind_error)) != 1) {
            if (bind_error[0]) {
                if (!bind_errors.empty()) bind_errors += "\n";
                bind_errors += path + ": " + bind_error;
            }
            continue;
        }
        api.dll = LoadLibraryA(path.c_str());
        if (api.dll) break;
    }
    if (!api.dll) {
        last_error_ref() = bind_errors.empty()
            ? "OliviaAuth.dll could not be loaded. Put the app-specific DLL beside your executable or call set_dll_path()."
            : bind_errors;
        last_code_ref() = OliviaErrorCode::InvalidConfig;
        return false;
    }
    api.init_ex = reinterpret_cast<fn_init_ex>(proc("olivia_init_ex"));
    api.free_ctx = reinterpret_cast<fn_free>(proc("olivia_free"));
    api.license = reinterpret_cast<fn_license>(proc("olivia_license"));
    api.login = reinterpret_cast<fn_login>(proc("olivia_login"));
    api.get_var = reinterpret_cast<fn_get_var>(proc("olivia_get_app_var"));
    api.get_all = reinterpret_cast<fn_get_all>(proc("olivia_get_all_app_vars"));
    api.get_user_var = reinterpret_cast<fn_get_user_var>(proc("olivia_get_user_var"));
    api.get_or_clone_user_var = reinterpret_cast<fn_get_or_clone_user_var>(proc("olivia_get_or_clone_user_var"));
    api.set_user_var = reinterpret_cast<fn_set_user_var>(proc("olivia_set_user_var"));
    api.reset_user_var = reinterpret_cast<fn_reset_user_var>(proc("olivia_reset_user_var_from_app_var"));
    api.has_sub = reinterpret_cast<fn_has_sub>(proc("olivia_has_subscription"));
    api.webhook = reinterpret_cast<fn_webhook>(proc("olivia_webhook"));
    api.webmenu = reinterpret_cast<fn_webmenu>(proc("olivia_webmenu_push_state"));
    api.session_id = reinterpret_cast<fn_session_id>(proc("olivia_get_session_id"));
    api.webmenu_url = reinterpret_cast<fn_webmenu_url>(proc("olivia_webmenu_url"));
    api.webmenu_get_config = reinterpret_cast<fn_webmenu_get_config>(proc("olivia_webmenu_get_config"));
    api.webmenu_start_config_poll = reinterpret_cast<fn_webmenu_start_config_poll>(proc("olivia_webmenu_start_config_poll"));
    api.webmenu_stop_config_poll = reinterpret_cast<fn_webmenu_stop_config_poll>(proc("olivia_webmenu_stop_config_poll"));
    api.register_command = reinterpret_cast<fn_register_command>(proc("olivia_register_command"));
    api.subscribe_commands = reinterpret_cast<fn_subscribe_commands>(proc("olivia_subscribe_commands"));
    api.set_session_expired = reinterpret_cast<fn_set_session_expired>(proc("olivia_set_session_expired_callback"));
    api.heartbeat = reinterpret_cast<fn_heartbeat>(proc("olivia_heartbeat"));
    api.finalize_session = reinterpret_cast<fn_finalize_session>(proc("olivia_finalize_session"));
    api.sub_time = reinterpret_cast<fn_sub_time>(proc("olivia_subscription_time_left"));
    api.username = reinterpret_cast<fn_username>(proc("olivia_get_username"));
    api.last_error = reinterpret_cast<fn_last_error>(proc("olivia_last_error"));
    api.generate_hwid = reinterpret_cast<fn_generate_hwid>(proc("olivia_core_generate_hwid"));
    api.shield_protocol_version = reinterpret_cast<fn_shield_protocol_version>(
        proc("olivia_shield_protocol_version"));
    api.shield_unlock = reinterpret_cast<fn_shield_unlock>(proc("olivia_shield_unlock"));
    api.shield_heartbeat = reinterpret_cast<fn_shield_heartbeat>(
        proc("olivia_shield_heartbeat"));
    api.shield_heartbeat_interval_ms = reinterpret_cast<fn_shield_heartbeat_interval_ms>(
        proc("olivia_shield_heartbeat_interval_ms"));
    api.shield_copy_payload = reinterpret_cast<fn_shield_copy_payload>(
        proc("olivia_shield_copy_payload"));
    api.shield_set_security_event_callback =
        reinterpret_cast<fn_shield_set_security_event_callback>(
            proc("olivia_shield_set_security_event_callback"));
    api.shield_get_security_event_stats =
        reinterpret_cast<fn_shield_get_security_event_stats>(
            proc("olivia_shield_get_security_event_stats"));
    api.shield_get_security_event_stats_ex =
        reinterpret_cast<fn_shield_get_security_event_stats_ex>(
            proc("olivia_shield_get_security_event_stats_ex"));
    api.shield_stop_security_event_monitor =
        reinterpret_cast<fn_shield_stop_security_event_monitor>(
            proc("olivia_shield_stop_security_event_monitor"));
    if (!api.init_ex || !api.free_ctx || !api.license || !api.login || !api.get_var ||
        !api.has_sub || !api.webhook || !api.username || !api.last_error) {
        last_error_ref() = "OliviaAuth.dll is outdated. Download a fresh SDK from the dashboard.";
        last_code_ref() = OliviaErrorCode::InvalidConfig;
        return false;
    }
    return true;
#endif
}

inline void copy_to_clipboard(const std::string& text) {
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (mem) {
        void* ptr = GlobalLock(mem);
        if (ptr) {
            memcpy(ptr, text.c_str(), text.size() + 1);
            GlobalUnlock(mem);
            SetClipboardData(CF_TEXT, mem);
            mem = nullptr;
        }
    }
    if (mem) GlobalFree(mem);
    CloseClipboard();
#else
    (void)text;
#endif
}

inline void emit_error();

inline std::map<std::string, OliviaValue> parse_object(const std::string& raw) {
    std::map<std::string, OliviaValue> out;
    size_t i = 0;
    auto skip_ws = [&]() { while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i; };
    auto parse_string = [&]() {
        std::string quoted;
        detail::ScopedStringWipe wipe_quoted(quoted);
        if (i >= raw.size() || raw[i] != '"') return quoted;
        quoted.push_back(raw[i++]);
        bool esc = false;
        while (i < raw.size()) {
            char c = raw[i++];
            quoted.push_back(c);
            if (esc) { esc = false; continue; }
            if (c == '\\') { esc = true; continue; }
            if (c == '"') break;
        }
        return OliviaValue::from_json_literal(quoted).as_string();
    };
    skip_ws();
    if (i >= raw.size() || raw[i++] != '{') return out;
    while (i < raw.size()) {
        skip_ws();
        if (i < raw.size() && raw[i] == '}') break;
        std::string key = parse_string();
        skip_ws();
        if (i >= raw.size() || raw[i++] != ':') break;
        skip_ws();
        size_t start = i;
        int depth = 0;
        bool in_str = false, esc = false;
        while (i < raw.size()) {
            char c = raw[i];
            if (in_str) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') in_str = false;
            } else {
                if (c == '"') in_str = true;
                else if (c == '{' || c == '[') ++depth;
                else if (c == '}' || c == ']') {
                    if (depth == 0) break;
                    --depth;
                } else if (c == ',' && depth == 0) break;
            }
            ++i;
        }
        std::string value_json = raw.substr(start, i - start);
        detail::ScopedStringWipe wipe_value_json(value_json);
        out[key] = OliviaValue::from_json_literal(value_json);
        skip_ws();
        if (i < raw.size() && raw[i] == ',') { ++i; continue; }
        if (i < raw.size() && raw[i] == '}') break;
    }
    return out;
}

inline std::map<std::string, OliviaValue> parse_object(const char* raw) {
    std::string input = raw ? raw : "";
    ScopedStringWipe wipe_input(input);
    return parse_object(input);
}

struct ScopedBufferWipe {
    void* memory;
    size_t length;

    ScopedBufferWipe(void* value, size_t size) : memory(value), length(size) {}
    ScopedBufferWipe(const ScopedBufferWipe&) = delete;
    ScopedBufferWipe& operator=(const ScopedBufferWipe&) = delete;
    ~ScopedBufferWipe() { secure_zero(memory, length); }
};

inline bool is_uuid7_request_id(const std::string& value) {
    if (value.size() != 36 || value[8] != '-' || value[13] != '-' ||
        value[18] != '-' || value[23] != '-' || value[14] != '7') {
        return false;
    }
    const char variant = static_cast<char>(std::tolower(static_cast<unsigned char>(value[19])));
    if (variant < '8' || variant > 'b') return false;
    for (size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) continue;
        if (!std::isxdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
}

inline bool is_protected_operation_name(const std::string& value) {
    if (value.empty() || value.size() > 128) return false;
    for (unsigned char ch : value) {
        const bool ascii_alpha = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        const bool ascii_digit = ch >= '0' && ch <= '9';
        if (!(ascii_alpha || ascii_digit || ch == '_' || ch == '-')) return false;
    }
    return true;
}

} // namespace detail

inline std::string new_protected_operation_request_id() {
    std::array<uint8_t, 16> value{};
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, value.data(), static_cast<ULONG>(value.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        return {};
    }
#else
    try {
        std::random_device random;
        for (auto& byte : value) byte = static_cast<uint8_t>(random());
    } catch (...) {
        return {};
    }
#endif
    uint64_t timestamp_ms = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    for (int i = 5; i >= 0; --i) {
        value[static_cast<size_t>(i)] = static_cast<uint8_t>(timestamp_ms & 0xff);
        timestamp_ms >>= 8;
    }
    value[6] = static_cast<uint8_t>((value[6] & 0x0f) | 0x70);
    value[8] = static_cast<uint8_t>((value[8] & 0x3f) | 0x80);
    static const char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(36);
    for (size_t i = 0; i < value.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) result.push_back('-');
        result.push_back(hex[value[i] >> 4]);
        result.push_back(hex[value[i] & 0x0f]);
    }
    return result;
}

class OliviaProtectedPayload {
public:
    OliviaProtectedPayload() = default;
    OliviaProtectedPayload(const OliviaProtectedPayload&) = delete;
    OliviaProtectedPayload& operator=(const OliviaProtectedPayload&) = delete;

    OliviaProtectedPayload(OliviaProtectedPayload&& other) noexcept
        : bytes_(std::move(other.bytes_)) {}

    OliviaProtectedPayload& operator=(OliviaProtectedPayload&& other) noexcept {
        if (this != &other) {
            clear();
            bytes_ = std::move(other.bytes_);
        }
        return *this;
    }

    ~OliviaProtectedPayload() { clear(); }

    explicit operator bool() const { return !bytes_.empty(); }
    bool empty() const { return bytes_.empty(); }
    size_t size() const { return bytes_.size(); }
    const uint8_t* data() const { return bytes_.data(); }

private:
    friend class OliviaSession;

    void clear() noexcept {
        // Wipe the full allocation, including spare capacity that may contain
        // bytes left by an earlier resize or move assignment.
        try {
            const size_t capacity = bytes_.capacity();
            if (capacity > bytes_.size()) bytes_.resize(capacity);
        } catch (...) {
            // Still clear the active payload if capacity expansion fails.
        }
        if (!bytes_.empty()) detail::secure_zero(bytes_.data(), bytes_.size());
        bytes_.clear();
    }

    std::vector<uint8_t> bytes_;
};

inline void set_dll_path(const std::string& path) {
    std::lock_guard<std::mutex> lock(detail::mutex_ref());
    detail::explicit_dll_path_ref() = path;
}

inline void set_runtime_directory(const std::string& directory) {
    std::lock_guard<std::mutex> lock(detail::mutex_ref());
    detail::runtime_directory_ref() = directory;
}

class OliviaSession {
public:
    OliviaSession() = default;
    explicit OliviaSession(detail::olivia_session_t h) : handle_(h) {}

    explicit operator bool() const { return handle_ != nullptr; }
    bool is_valid() const { return handle_ != nullptr; }

    std::string username() const {
        char buf[4096] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().username || detail::api_ref().username(handle_, buf, sizeof(buf)) < 0) return "";
        return buf;
    }

    bool has_subscription(const std::string& level = "") const {
        return detail::api_ref().has_sub && detail::api_ref().has_sub(handle_, level.c_str()) == 1;
    }

    std::string subscription_time_left(const std::string& level = "") const {
        char buf[4096] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().sub_time || detail::api_ref().sub_time(handle_, level.c_str(), buf, sizeof(buf)) < 0) return "";
        return buf;
    }

    OliviaValue get_app_var(const std::string& name) const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().get_var || detail::api_ref().get_var(handle_, name.c_str(), buf, sizeof(buf)) < 0) return OliviaValue();
        return OliviaValue::from_json_literal(buf);
    }

    // The raw JSON view is valid only until the callback returns. The stack
    // buffer is wiped on normal return and during exception unwinding.
    template <typename Consumer>
    bool with_app_var_json(const std::string& name, Consumer&& consumer) const {
        auto& api = detail::api_ref();
        if (!handle_ || !api.get_var) return false;
        char buffer[65536] = {0};
        detail::ScopedBufferWipe wipe_buffer(buffer, sizeof(buffer));
        if (api.get_var(handle_, name.c_str(), buffer, sizeof(buffer)) < 0) return false;
        const char* terminator = static_cast<const char*>(
            std::memchr(buffer, '\0', sizeof(buffer)));
        if (!terminator) return false;
        const size_t length = static_cast<size_t>(terminator - buffer);
        std::forward<Consumer>(consumer)(buffer, length);
        return true;
    }

    std::map<std::string, OliviaValue> get_all_app_vars() const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().get_all || detail::api_ref().get_all(handle_, buf, sizeof(buf)) < 0) return {};
        return detail::parse_object(buf);
    }

    template <typename Consumer>
    bool with_all_app_vars_json(Consumer&& consumer) const {
        auto& api = detail::api_ref();
        if (!handle_ || !api.get_all) return false;
        char buffer[65536] = {0};
        detail::ScopedBufferWipe wipe_buffer(buffer, sizeof(buffer));
        if (api.get_all(handle_, buffer, sizeof(buffer)) < 0) return false;
        const char* terminator = static_cast<const char*>(
            std::memchr(buffer, '\0', sizeof(buffer)));
        if (!terminator) return false;
        const size_t length = static_cast<size_t>(terminator - buffer);
        std::forward<Consumer>(consumer)(buffer, length);
        return true;
    }

    OliviaValue get_user_var(const std::string& name) const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().get_user_var || detail::api_ref().get_user_var(handle_, name.c_str(), buf, sizeof(buf)) < 0) return OliviaValue();
        return OliviaValue::from_json_literal(buf);
    }

    OliviaValue get_or_clone_user_var(const std::string& name, const std::string& fallback_app_var_name = "") const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        const char* fallback = fallback_app_var_name.empty() ? name.c_str() : fallback_app_var_name.c_str();
        if (!detail::api_ref().get_or_clone_user_var ||
            detail::api_ref().get_or_clone_user_var(handle_, name.c_str(), fallback, buf, sizeof(buf)) < 0) {
            return OliviaValue();
        }
        return OliviaValue::from_json_literal(buf);
    }

    bool set_user_var_json(const std::string& name, const std::string& value_json) const {
        return detail::api_ref().set_user_var &&
            detail::api_ref().set_user_var(handle_, name.c_str(), value_json.c_str()) == 1;
    }

    bool set_user_var(const std::string& name, const OliviaValue& value) const {
        std::string serialized = value.to_json_literal();
        detail::ScopedStringWipe wipe_serialized(serialized);
        return set_user_var_json(name, serialized);
    }

    OliviaValue reset_user_var_from_app_var(const std::string& name, const std::string& app_var_name = "") const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        const char* fallback = app_var_name.empty() ? name.c_str() : app_var_name.c_str();
        if (!detail::api_ref().reset_user_var ||
            detail::api_ref().reset_user_var(handle_, name.c_str(), fallback, buf, sizeof(buf)) < 0) {
            return OliviaValue();
        }
        return OliviaValue::from_json_literal(buf);
    }

    std::string webhook_call(const std::string& webhook_id, const std::string& payload = "{}") const {
        char buf[65536] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().webhook || detail::api_ref().webhook(handle_, webhook_id.c_str(), payload.c_str(), buf, sizeof(buf)) < 0) return "";
        return buf;
    }

    std::string protected_operation(const std::string& operation_id,
                                    const std::string& request_id,
                                    const std::string& payload = "{}") const {
        if (!detail::is_protected_operation_name(operation_id) ||
            !detail::is_uuid7_request_id(request_id)) return "";
        const std::string transport_id =
            "__olivia_protected_v1__:" + request_id + ":" + operation_id;
        return webhook_call(transport_id, payload);
    }

    bool webmenu_push_state(const std::map<std::string, OliviaValue>& values) const {
        std::string json = "{";
        detail::ScopedStringWipe wipe_json(json);
        bool first = true;
        for (const auto& kv : values) {
            if (!first) json.push_back(',');
            first = false;
            std::string key_json = OliviaValue(kv.first).to_json_literal();
            detail::ScopedStringWipe wipe_key_json(key_json);
            std::string value_json = kv.second.to_json_literal();
            detail::ScopedStringWipe wipe_value_json(value_json);
            json += key_json;
            json.push_back(':');
            json += value_json;
        }
        json.push_back('}');
        return detail::api_ref().webmenu && detail::api_ref().webmenu(handle_, json.c_str()) == 1;
    }

    std::string session_id() const {
        char buf[4096] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (detail::api_ref().session_id && detail::api_ref().session_id(handle_, buf, sizeof(buf)) > 0) return buf;
        return "";
    }

    // Use this scoped accessor when code only needs to forward the bearer
    // session ID. Its stack buffer is wiped on return and exception unwinding.
    template <typename Consumer>
    bool with_session_id(Consumer&& consumer) const {
        auto& api = detail::api_ref();
        if (!api.session_id) return false;
        char value[4096] = {0};
        detail::ScopedBufferWipe wipe_value(value, sizeof(value));
        const int length = api.session_id(handle_, value, sizeof(value));
        if (length <= 0 || static_cast<size_t>(length) >= sizeof(value) || value[0] == '\0')
            return false;
        std::forward<Consumer>(consumer)(value, static_cast<size_t>(length));
        return true;
    }

    std::string webmenu_url(const std::string& slug, const std::string& base_url = "") const {
        char buf[4096] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (detail::api_ref().webmenu_url &&
            detail::api_ref().webmenu_url(
                handle_,
                slug.c_str(),
                base_url.empty() ? nullptr : base_url.c_str(),
                buf,
                sizeof(buf)
            ) > 0) {
            return buf;
        }
        return "";
    }

    bool heartbeat() const;

    OliviaProtectedPayload protected_payload() const {
        OliviaProtectedPayload payload;
        auto& api = detail::api_ref();
        if (!api.shield_copy_payload) return payload;
        uint32_t required_size = 0;
        if (api.shield_copy_payload(nullptr, 0, &required_size) != 1 ||
            required_size == 0) return payload;
        payload.bytes_.resize(required_size);
        uint32_t copied_size = 0;
        if (api.shield_copy_payload(payload.bytes_.data(), required_size,
                &copied_size) != 1 || copied_size != required_size) {
            payload.clear();
        }
        return payload;
    }

    // Prefer this scoped form for sensitive data. The view is valid only for
    // the duration of the callback; OliviaProtectedPayload wipes its owned
    // copy on normal return and during exception unwinding.
    template <typename Consumer>
    bool with_protected_payload(Consumer&& consumer) const {
        auto payload = protected_payload();
        if (!payload) return false;
        std::forward<Consumer>(consumer)(payload.data(), payload.size());
        return true;
    }

    bool finalize_session() const {
        auto& api = detail::api_ref();
        if (handle_ && detail::is_active_v2_heartbeat_handle(handle_) &&
            api.shield_protocol_version && api.shield_protocol_version() == 2) {
            detail::fail_v2_session_heartbeat();
        }
        return !api.finalize_session || api.finalize_session(handle_) == 1;
    }

    std::string webmenu_get_config() const {
        char buf[131072] = {0};
        detail::ScopedBufferWipe wipe_buf(buf, sizeof(buf));
        if (!detail::api_ref().webmenu_get_config ||
            detail::api_ref().webmenu_get_config(handle_, buf, sizeof(buf)) <= 0) {
            return "";
        }
        return buf;
    }

    bool webmenu_start_config_poll(WebmenuConfigHandler handler, int interval_ms = 1000) const {
        if (!handler || !detail::api_ref().webmenu_start_config_poll) {
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
            detail::webmenu_config_handler_ref() = std::move(handler);
        }
        if (detail::api_ref().webmenu_start_config_poll(handle_, interval_ms, detail::webmenu_config_trampoline) == 1) {
            return true;
        }
        {
            std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
            detail::webmenu_config_handler_ref() = nullptr;
        }
        return false;
    }

    void webmenu_stop_config_poll() const {
        if (detail::api_ref().webmenu_stop_config_poll) {
            detail::api_ref().webmenu_stop_config_poll(handle_);
        }
        std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
        detail::webmenu_config_handler_ref() = nullptr;
    }

    bool subscribe_commands() const {
        return detail::api_ref().subscribe_commands && detail::api_ref().subscribe_commands(handle_) == 1;
    }

    bool on_command(const std::string& name, CommandHandler handler) const {
        if (name.empty() || !handler || !detail::api_ref().register_command) {
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
            detail::command_handlers_ref()[name] = std::move(handler);
        }
        if (detail::api_ref().register_command(handle_, name.c_str(), detail::command_trampoline) == 1) {
            subscribe_commands();
            return true;
        }
        {
            std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
            detail::command_handlers_ref().erase(name);
        }
        return false;
    }

    std::string last_error() const;

private:
    detail::olivia_session_t handle_ = nullptr;
};

inline OliviaSession& session_obj_ref() { static OliviaSession s; return s; }

inline std::string last_error() {
    if (detail::api_ref().last_error) {
        const char* err = detail::api_ref().last_error(detail::ctx_ref());
        if (err && err[0]) return err;
    }
    return detail::last_error_ref();
}

inline OliviaErrorCode last_error_code() { return detail::last_code_ref(); }

inline std::string diagnostic_report() {
    std::string err = last_error();
    if (err.empty()) return "";
    std::ostringstream ss;
    ss << "OliviaAuth diagnostic\n";
    ss << "error_code=" << static_cast<int>(last_error_code()) << "\n";
    ss << "message=" << err << "\n";
    ss << "dll_path=" << detail::dll_path() << "\n";
    ss << "initialized=" << (detail::ctx_ref() ? "true" : "false") << "\n";
    ss << "authenticated=" << (detail::session_ref() ? "true" : "false") << "\n";
    return ss.str();
}

namespace detail {
inline void emit_error() {
    std::string report = diagnostic_report();
    if (report.empty() || display_ref() == ErrorDisplay::Silent) return;
#ifdef _WIN32
    if (display_ref() == ErrorDisplay::PopupCopyDetails) copy_to_clipboard(report);
    if (display_ref() == ErrorDisplay::Console) {
        std::cerr << report << std::endl;
        OutputDebugStringA(report.c_str());
    } else {
        MessageBoxA(nullptr, report.c_str(), "OliviaAuth error", MB_ICONERROR | MB_OK);
    }
#else
    std::cerr << report << std::endl;
#endif
}

inline void emit_normal_error() {
    if (display_ref() == ErrorDisplay::Silent) return;
    std::string err = last_error();
    if (err.empty()) return;
    std::string line = "OliviaAuth error: " + err + "\n";
    std::cerr << line;
#ifdef _WIN32
    OutputDebugStringA(line.c_str());
#endif
}

#ifdef _WIN32
inline std::string crash_report(const char* reason, EXCEPTION_POINTERS* info = nullptr, int signal_number = 0) {
    std::ostringstream ss;
    ss << "OliviaAuth crash diagnostic\n";
    if (reason && reason[0]) ss << "reason=" << reason << "\n";
    ss << "error_code=" << static_cast<int>(last_error_code()) << "\n";
    ss << "last_error=" << last_error() << "\n";
    ss << "dll_path=" << dll_path() << "\n";
    ss << "initialized=" << (ctx_ref() ? "true" : "false") << "\n";
    ss << "authenticated=" << (session_ref() ? "true" : "false") << "\n";
    if (signal_number) {
        ss << "signal=" << signal_number << "\n";
    }
    if (info && info->ExceptionRecord) {
        ss << "exception_code=0x" << std::hex << info->ExceptionRecord->ExceptionCode << "\n";
        ss << "exception_address=0x" << reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress) << "\n";
    }
    return ss.str();
}

inline void show_crash_report(const char* reason, EXCEPTION_POINTERS* info = nullptr, int signal_number = 0) {
    std::string report = crash_report(reason, info, signal_number);
    std::cerr << report << std::flush;
    OutputDebugStringA(report.c_str());
    if (display_ref() == ErrorDisplay::Silent || display_ref() == ErrorDisplay::Console) {
        return;
    }
    if (display_ref() == ErrorDisplay::PopupCopyDetails) {
        copy_to_clipboard(report);
    }
    MessageBoxA(nullptr, report.c_str(), "OliviaAuth crash", MB_ICONERROR | MB_OK);
}

inline LONG WINAPI crash_filter(EXCEPTION_POINTERS* info) {
    show_crash_report("unhandled_exception", info);
    return EXCEPTION_EXECUTE_HANDLER;
}

inline void terminate_handler() {
    show_crash_report("terminate");
    ExitProcess(0xC0000409);
}

inline void signal_handler(int signal_number) {
    show_crash_report("signal", nullptr, signal_number);
    ExitProcess(0xC0000409);
}

#ifdef _MSC_VER
inline void invalid_parameter_handler(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t) {
    show_crash_report("invalid_parameter");
    ExitProcess(0xC0000409);
}

inline void purecall_handler() {
    show_crash_report("pure_virtual_call");
    ExitProcess(0xC0000409);
}
#endif
#endif
} // namespace detail

inline std::string OliviaSession::last_error() const { return oliviauth::last_error(); }

inline void set_error_display(ErrorDisplay display) { detail::display_ref() = display; }

inline void install_crash_handler() {
#ifdef _WIN32
    SetUnhandledExceptionFilter(detail::crash_filter);
    std::set_terminate(detail::terminate_handler);
    std::signal(SIGABRT, detail::signal_handler);
    std::signal(SIGFPE, detail::signal_handler);
    std::signal(SIGILL, detail::signal_handler);
    std::signal(SIGSEGV, detail::signal_handler);
#ifdef _MSC_VER
    _set_invalid_parameter_handler(detail::invalid_parameter_handler);
    _set_purecall_handler(detail::purecall_handler);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#endif
}

inline bool init(const std::string& version, const std::string& mode) {
    std::lock_guard<std::mutex> lock(detail::mutex_ref());
    if (detail::ctx_ref()) return true;
    if (version.empty()) {
        detail::last_error_ref() = "Invalid config: version is empty";
        detail::last_code_ref() = OliviaErrorCode::InvalidConfig;
        detail::emit_error();
        return false;
    }
    if (!detail::load_api()) {
        detail::emit_error();
        return false;
    }
    const char* mode_arg = mode.empty() ? "socket" : mode.c_str();
    detail::ctx_ref() = detail::api_ref().init_ex(nullptr, nullptr, version.c_str(), nullptr, nullptr, nullptr, mode_arg, nullptr);
    if (!detail::ctx_ref()) {
        const char* err = detail::api_ref().last_error ? detail::api_ref().last_error(nullptr) : nullptr;
        detail::last_error_ref() = err && err[0] ? err : "OliviaAuth init failed.";
        detail::last_code_ref() = OliviaErrorCode::Authentication;
        detail::emit_error();
        return false;
    }
    detail::last_error_ref().clear();
    detail::last_code_ref() = OliviaErrorCode::None;
    return true;
}

inline bool init(const std::string& version, Mode mode = Mode::Socket) {
    return init(version, mode == Mode::Http ? "http" : "socket");
}

namespace detail {
inline void secure_zero(void* memory, size_t length) {
    volatile unsigned char* p = static_cast<volatile unsigned char*>(memory);
    while (length-- > 0) *p++ = 0;
}

[[noreturn]] inline void fail_v2_session_heartbeat() {
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), 0xDEAD0006);
#endif
    std::abort();
}

inline std::mutex& v2_heartbeat_worker_mutex_ref() {
    static std::mutex mutex;
    return mutex;
}

inline std::condition_variable& v2_heartbeat_worker_cv_ref() {
    static std::condition_variable condition;
    return condition;
}

inline std::thread& v2_heartbeat_worker_thread_ref() {
    static std::thread worker;
    return worker;
}

inline bool& v2_heartbeat_worker_stop_ref() {
    static bool stop = true;
    return stop;
}

inline std::recursive_mutex& v2_heartbeat_request_mutex_ref() {
    static std::recursive_mutex mutex;
    return mutex;
}

inline std::chrono::steady_clock::time_point& v2_heartbeat_last_success_ref() {
    static std::chrono::steady_clock::time_point last_success{};
    return last_success;
}

inline bool& v2_heartbeat_has_success_ref() {
    static bool has_success = false;
    return has_success;
}

inline bool perform_session_heartbeat(olivia_session_t handle) {
    if (!handle) return false;
    Api& api = api_ref();
    const int protocol_version = api.shield_protocol_version
        ? api.shield_protocol_version() : 1;
    if (protocol_version == 1)
        return api.heartbeat && api.heartbeat(handle) == 1;
    if (protocol_version != 2) return false;

    std::lock_guard<std::recursive_mutex> request_lock(v2_heartbeat_request_mutex_ref());
    const auto now = std::chrono::steady_clock::now();
    // The default key-service limit is six heartbeats per minute. Leave margin
    // for fixed-window boundaries while keeping 30-second leases renewable.
    if (v2_heartbeat_has_success_ref() &&
        now - v2_heartbeat_last_success_ref() < std::chrono::seconds(12)) {
        return true;
    }
    if (!api.heartbeat || api.heartbeat(handle) != 1 ||
        !api.shield_heartbeat || !api.session_id) {
        fail_v2_session_heartbeat();
    }

    char session_id[4096] = {};
    ScopedBufferWipe wipe_session_id(session_id, sizeof(session_id));
    const int length = api.session_id(handle, session_id, sizeof(session_id));
    const bool valid_session_id = length > 0 &&
        static_cast<size_t>(length) < sizeof(session_id) && session_id[0] != '\0';
    if (!valid_session_id || api.shield_heartbeat(session_id) != 1)
        fail_v2_session_heartbeat();

    v2_heartbeat_last_success_ref() = std::chrono::steady_clock::now();
    v2_heartbeat_has_success_ref() = true;
    return true;
}

inline bool is_active_v2_heartbeat_handle(olivia_session_t handle) {
    std::lock_guard<std::mutex> lock(v2_heartbeat_worker_mutex_ref());
    return handle && v2_heartbeat_handle_ref() == handle;
}

inline void stop_v2_heartbeat_worker() {
    std::thread worker_to_join;
    {
        std::lock_guard<std::mutex> lock(v2_heartbeat_worker_mutex_ref());
        v2_heartbeat_worker_stop_ref() = true;
        v2_heartbeat_worker_cv_ref().notify_all();
        auto& worker = v2_heartbeat_worker_thread_ref();
        if (worker.joinable()) {
            if (worker.get_id() == std::this_thread::get_id()) {
                worker.detach();
            } else {
                worker_to_join = std::move(worker);
            }
        }
    }
    if (worker_to_join.joinable()) worker_to_join.join();
    std::lock_guard<std::mutex> lock(v2_heartbeat_worker_mutex_ref());
    v2_heartbeat_handle_ref() = nullptr;
}

inline bool start_v2_heartbeat_worker(olivia_session_t handle) {
    Api& api = api_ref();
    if (!handle || !api.heartbeat || !api.shield_heartbeat || !api.session_id ||
        !api.shield_heartbeat_interval_ms) return false;
    stop_v2_heartbeat_worker();
    {
        std::lock_guard<std::recursive_mutex> request_lock(v2_heartbeat_request_mutex_ref());
        v2_heartbeat_last_success_ref() = std::chrono::steady_clock::time_point{};
        v2_heartbeat_has_success_ref() = false;
    }
    std::lock_guard<std::mutex> lock(v2_heartbeat_worker_mutex_ref());
    v2_heartbeat_worker_stop_ref() = false;
    v2_heartbeat_handle_ref() = handle;
    try {
        v2_heartbeat_worker_thread_ref() = std::thread([handle]() {
            Api& worker_api = api_ref();
            for (;;) {
                const int interval_ms = worker_api.shield_heartbeat_interval_ms
                    ? worker_api.shield_heartbeat_interval_ms() : 0;
                if (interval_ms <= 0) fail_v2_session_heartbeat();

                std::unique_lock<std::mutex> wait_lock(v2_heartbeat_worker_mutex_ref());
                if (v2_heartbeat_worker_cv_ref().wait_for(
                        wait_lock, std::chrono::milliseconds(interval_ms), [] {
                            return v2_heartbeat_worker_stop_ref();
                        })) return;
                wait_lock.unlock();

                if (!perform_session_heartbeat(handle))
                    fail_v2_session_heartbeat();
            }
        });
    } catch (...) {
        v2_heartbeat_worker_stop_ref() = true;
        v2_heartbeat_handle_ref() = nullptr;
        return false;
    }
    return true;
}

inline bool prepare_authenticated_session_for_shield() {
    Api& api = api_ref();
    if (!api.shield_protocol_version) return true;

    const int protocol_version = api.shield_protocol_version();
    if (protocol_version == 1) return true;
    if (protocol_version != 2 || !api.heartbeat || !api.shield_unlock || !api.shield_heartbeat ||
        !api.shield_heartbeat_interval_ms || !api.session_id) {
        last_error_ref() = "Shield runtime protocol is unsupported or incomplete.";
        last_code_ref() = OliviaErrorCode::Crypto;
        return false;
    }

    char session_id[4096] = {0};
    char runtime_error[512] = {0};
    ScopedBufferWipe wipe_session_id(session_id, sizeof(session_id));
    ScopedBufferWipe wipe_runtime_error(runtime_error, sizeof(runtime_error));
    const int session_id_len = api.session_id(session_ref(), session_id, sizeof(session_id));
    if (session_id_len <= 0 || session_id[0] == '\0' ||
        static_cast<size_t>(session_id_len) >= sizeof(session_id)) {
        secure_zero(session_id, sizeof(session_id));
        secure_zero(runtime_error, sizeof(runtime_error));
        last_error_ref() = "Shield v2 requires an authenticated Olivia session.";
        last_code_ref() = OliviaErrorCode::Authentication;
        return false;
    }

    const int unlock_result = api.shield_unlock(session_id, runtime_error, sizeof(runtime_error));
    secure_zero(session_id, sizeof(session_id));
    secure_zero(runtime_error, sizeof(runtime_error));
    if (unlock_result != 1) {
        last_error_ref() = "Shield could not authorize and unlock protected code.";
        last_code_ref() = OliviaErrorCode::Crypto;
        return false;
    }
    return true;
}

inline bool finalize_session_handle(olivia_session_t handle) {
    if (!handle) return true;
    Api& api = api_ref();
    if (api.webmenu_stop_config_poll) {
        api.webmenu_stop_config_poll(handle);
    }
    return api.finalize_session && api.finalize_session(handle) == 1;
}

inline void forget_retired_session(olivia_session_t handle) {
    auto& retired = retired_session_ref();
    for (auto it = retired.begin(); it != retired.end();) {
        if (*it == handle) it = retired.erase(it);
        else ++it;
    }
}

inline void retire_session(olivia_session_t handle) {
    if (!handle || finalize_session_handle(handle)) return;
    auto& retired = retired_session_ref();
    for (const auto existing : retired) {
        if (existing == handle) return;
    }
    retired.push_back(handle);
}

inline bool accept_authenticated_session(olivia_session_t previous_session) {
    const olivia_session_t candidate = session_ref();
    forget_retired_session(candidate);
    if (!prepare_authenticated_session_for_shield()) {
        if (candidate && candidate != previous_session) {
            retire_session(candidate);
        }
        session_ref() = previous_session;
        session_obj_ref() = OliviaSession(previous_session);
        return false;
    }
    if (api_ref().shield_protocol_version &&
        api_ref().shield_protocol_version() == 2 &&
        !start_v2_heartbeat_worker(candidate)) {
        fail_v2_session_heartbeat();
    }
    session_obj_ref() = OliviaSession(session_ref());
    session_obj_ref().subscribe_commands();
    last_error_ref().clear();
    last_code_ref() = OliviaErrorCode::None;
    if (previous_session && previous_session != candidate) {
        retire_session(previous_session);
    }
    return true;
}

inline bool perform_license(const char* license_key, const char* hwid) {
    if (!license_key) {
        detail::last_error_ref() = "Olivia license key is missing.";
        detail::last_code_ref() = OliviaErrorCode::InvalidConfig;
        detail::emit_normal_error();
        return false;
    }
    if (!detail::ctx_ref() || !detail::api_ref().license) {
        detail::last_error_ref() = "OliviaAuth is not initialized.";
        detail::last_code_ref() = OliviaErrorCode::NotInitialized;
        detail::emit_normal_error();
        return false;
    }
    const olivia_session_t previous_session = detail::session_ref();
    const olivia_session_t candidate = detail::api_ref().license(
        detail::ctx_ref(), license_key, hwid);
    if (!candidate) {
        detail::last_error_ref() = last_error();
        detail::last_code_ref() = OliviaErrorCode::Authentication;
        detail::emit_normal_error();
        return false;
    }
    detail::session_ref() = candidate;
    if (!accept_authenticated_session(previous_session)) {
        detail::emit_normal_error();
        return false;
    }
    return true;
}
} // namespace detail

inline bool OliviaSession::heartbeat() const {
    return detail::perform_session_heartbeat(handle_);
}

inline bool license(const std::string& license_key) {
    return detail::perform_license(license_key.c_str(), nullptr);
}

inline bool license(const char* license_key) {
    return detail::perform_license(license_key, nullptr);
}

inline bool license(const std::string& license_key, const char* hwid) {
    return detail::perform_license(license_key.c_str(), hwid);
}

inline bool license(const char* license_key, const char* hwid) {
    return detail::perform_license(license_key, hwid);
}

inline bool license(const std::string& license_key, const std::string& hwid) {
    return detail::perform_license(license_key.c_str(), hwid.c_str());
}

namespace detail {
inline bool perform_login(const char* username, const char* password, const char* hwid, const char* two_factor) {
    if (!username || !password) {
        detail::last_error_ref() = "Olivia username or password is missing.";
        detail::last_code_ref() = OliviaErrorCode::InvalidConfig;
        detail::emit_normal_error();
        return false;
    }
    if (!detail::ctx_ref() || !detail::api_ref().login) {
        detail::last_error_ref() = "OliviaAuth is not initialized.";
        detail::last_code_ref() = OliviaErrorCode::NotInitialized;
        detail::emit_normal_error();
        return false;
    }
    const olivia_session_t previous_session = detail::session_ref();
    const olivia_session_t candidate = detail::api_ref().login(
        detail::ctx_ref(), username, password, hwid, two_factor ? two_factor : "");
    if (!candidate) {
        detail::last_error_ref() = last_error();
        detail::last_code_ref() = OliviaErrorCode::Authentication;
        detail::emit_normal_error();
        return false;
    }
    detail::session_ref() = candidate;
    if (!accept_authenticated_session(previous_session)) {
        detail::emit_normal_error();
        return false;
    }
    return true;
}
} // namespace detail

inline bool login(const std::string& username, const std::string& password) {
    return detail::perform_login(username.c_str(), password.c_str(), nullptr, "");
}

inline bool login(const char* username, const char* password) {
    return detail::perform_login(username, password, nullptr, "");
}

inline bool login(const std::string& username, const std::string& password, const char* hwid, const char* two_factor = "") {
    return detail::perform_login(username.c_str(), password.c_str(), hwid, two_factor);
}

inline bool login(const char* username, const char* password, const char* hwid, const char* two_factor = "") {
    return detail::perform_login(username, password, hwid, two_factor);
}

inline bool login(const std::string& username, const std::string& password, const std::string& hwid, const std::string& two_factor = "") {
    return detail::perform_login(
        username.c_str(), password.c_str(), hwid.c_str(), two_factor.c_str());
}

inline bool initialized() { return detail::ctx_ref() != nullptr; }
inline bool authenticated() { return detail::session_ref() != nullptr; }
inline OliviaSession* session() { return authenticated() ? &session_obj_ref() : nullptr; }
inline bool has_subscription(const std::string& level = "") { return session() && session()->has_subscription(level); }
inline OliviaValue get_app_var(const std::string& name) { return session() ? session()->get_app_var(name) : OliviaValue(); }
inline std::map<std::string, OliviaValue> get_all_app_vars() { return session() ? session()->get_all_app_vars() : std::map<std::string, OliviaValue>{}; }
template <typename Consumer>
inline bool with_app_var_json(const std::string& name, Consumer&& consumer) {
    return session() && session()->with_app_var_json(
        name, std::forward<Consumer>(consumer));
}
template <typename Consumer>
inline bool with_all_app_vars_json(Consumer&& consumer) {
    return session() && session()->with_all_app_vars_json(
        std::forward<Consumer>(consumer));
}
inline OliviaValue get_user_var(const std::string& name) { return session() ? session()->get_user_var(name) : OliviaValue(); }
inline OliviaValue get_or_clone_user_var(const std::string& name, const std::string& fallback_app_var_name = "") { return session() ? session()->get_or_clone_user_var(name, fallback_app_var_name) : OliviaValue(); }
inline bool set_user_var_json(const std::string& name, const std::string& value_json) { return session() && session()->set_user_var_json(name, value_json); }
inline bool set_user_var(const std::string& name, const OliviaValue& value) { return session() && session()->set_user_var(name, value); }
inline OliviaValue reset_user_var_from_app_var(const std::string& name, const std::string& app_var_name = "") { return session() ? session()->reset_user_var_from_app_var(name, app_var_name) : OliviaValue(); }
inline std::string webhook_call(const std::string& webhook_id, const std::string& payload = "{}") { return session() ? session()->webhook_call(webhook_id, payload) : ""; }
inline std::string protected_operation(const std::string& operation_id,
                                       const std::string& request_id,
                                       const std::string& payload = "{}") {
    return session() ? session()->protected_operation(operation_id, request_id, payload) : "";
}
inline bool webmenu_push_state(const std::map<std::string, OliviaValue>& values) { return session() && session()->webmenu_push_state(values); }
inline std::string session_id() { return session() ? session()->session_id() : ""; }
inline std::string webmenu_url(const std::string& slug, const std::string& base_url = "") { return session() ? session()->webmenu_url(slug, base_url) : ""; }
inline std::string webmenu_get_config() { return session() ? session()->webmenu_get_config() : ""; }
inline bool webmenu_start_config_poll(WebmenuConfigHandler handler, int interval_ms = 1000) { return session() && session()->webmenu_start_config_poll(std::move(handler), interval_ms); }
inline void webmenu_stop_config_poll() { if (session()) session()->webmenu_stop_config_poll(); }
inline bool finalize_session() { return !session() || session()->finalize_session(); }
inline bool subscribe_commands() { return session() && session()->subscribe_commands(); }
inline bool on_command(const std::string& name, CommandHandler handler) { return session() && session()->on_command(name, std::move(handler)); }
inline bool set_session_expired_callback(std::function<void()> handler) {
    if (!detail::ctx_ref() || !detail::api_ref().set_session_expired || !handler) return false;
    {
        std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
        detail::session_expired_handler_ref() = std::move(handler);
    }
    if (detail::api_ref().set_session_expired(detail::ctx_ref(), detail::session_expired_trampoline) == 1) {
        return true;
    }
    {
        std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
        detail::session_expired_handler_ref() = nullptr;
    }
    return false;
}
inline bool set_security_event_handler(OliviaSecurityEventHandler handler) {
    if (!detail::load_api() || !detail::api_ref().shield_set_security_event_callback)
        return false;
    const bool has_handler = static_cast<bool>(handler);
    {
        std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
        detail::security_event_handler_ref() = std::move(handler);
    }
    const auto callback = has_handler
        ? &detail::security_event_trampoline : nullptr;
    if (detail::api_ref().shield_set_security_event_callback(callback, nullptr) == 1)
        return true;
    {
        std::lock_guard<std::mutex> lock(detail::command_mutex_ref());
        detail::security_event_handler_ref() = nullptr;
    }
    return false;
}
inline bool get_security_event_stats(OliviaSecurityEventStats& stats) {
    if (!detail::load_api()) return false;
    stats = {};
    const auto& api = detail::api_ref();
    if (api.shield_get_security_event_stats_ex) {
        return api.shield_get_security_event_stats_ex(
            &stats.debug_detected, &stats.tampered_detected,
            &stats.pause_detected, &stats.vm_detected,
            &stats.code_injected, &stats.modules_loaded,
            &stats.dropped_events) == 1;
    }
    if (!api.shield_get_security_event_stats) return false;
    return api.shield_get_security_event_stats(
        &stats.code_injected, &stats.modules_loaded,
        &stats.dropped_events) == 1;
}
inline void show_last_error() { detail::emit_error(); }
inline void close() {
    if (detail::api_ref().shield_protocol_version &&
        detail::api_ref().shield_protocol_version() == 2 &&
        detail::is_active_v2_heartbeat_handle(detail::session_ref())) {
        detail::fail_v2_session_heartbeat();
    }
    detail::stop_v2_heartbeat_worker();
    if (detail::api_ref().shield_set_security_event_callback)
        detail::api_ref().shield_set_security_event_callback(nullptr, nullptr);
    {
        std::lock_guard<std::mutex> callbacks_lock(detail::command_mutex_ref());
        detail::security_event_handler_ref() = nullptr;
    }
    std::lock_guard<std::mutex> lock(detail::mutex_ref());
    for (const auto retired : detail::retired_session_ref())
        detail::finalize_session_handle(retired);
    detail::retired_session_ref().clear();
    if (detail::session_ref() && detail::api_ref().webmenu_stop_config_poll) {
        detail::api_ref().webmenu_stop_config_poll(detail::session_ref());
    }
    if (detail::session_ref() && detail::api_ref().finalize_session)
        detail::api_ref().finalize_session(detail::session_ref());
    if (detail::ctx_ref() && detail::api_ref().free_ctx) detail::api_ref().free_ctx(detail::ctx_ref());
    detail::ctx_ref() = nullptr;
    detail::session_ref() = nullptr;
    session_obj_ref() = OliviaSession();
    {
        std::lock_guard<std::mutex> callbacks_lock(detail::command_mutex_ref());
        detail::command_handlers_ref().clear();
        detail::session_expired_handler_ref() = nullptr;
        detail::webmenu_config_handler_ref() = nullptr;
    }
}

inline void unload_runtime() {
    close();
#ifdef _WIN32
    HMODULE dll = nullptr;
    detail::fn_shield_stop_security_event_monitor stop_monitor = nullptr;
    bool has_event_monitor = false;
    {
        std::lock_guard<std::mutex> lock(detail::mutex_ref());
        auto& api = detail::api_ref();
        dll = api.dll;
        stop_monitor = api.shield_stop_security_event_monitor;
        has_event_monitor = api.shield_set_security_event_callback != nullptr;
    }
    if (has_event_monitor && !stop_monitor) {
        // An event-capable loader must provide the matching stop operation.
        return;
    }
    if (stop_monitor && stop_monitor() != 1) {
        // Do not unload code that may still be executing on its monitor thread.
        return;
    }
    {
        std::lock_guard<std::mutex> lock(detail::mutex_ref());
        auto& api = detail::api_ref();
        if (api.dll != dll) return;
        api = detail::Api{};
    }
    if (dll) {
        FreeLibrary(dll);
    }
#endif
}

inline std::string generate_hwid() {
    if (!detail::load_api() || !detail::api_ref().generate_hwid) return "";
    const char* value = detail::api_ref().generate_hwid();
    return value ? value : "";
}

} // namespace oliviauth
