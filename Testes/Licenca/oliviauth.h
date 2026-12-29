#pragma once
#include <windows.h>
#include <atomic>
#include <string>
namespace oliviauth {
enum class Mode { Socket };
enum class ErrorDisplay { Silent };
enum class OliviaErrorCode { None, Connection, Authentication, SessionExpired,
    HWIDMismatch, UserBanned, SubscriptionExpired, VersionMismatch, AppDisabled,
    InvalidConfig, BindingMismatch, Crypto };
inline std::atomic<bool> init_ok{true};
inline std::atomic<bool> subscribed{true};
inline std::atomic<bool> heartbeat_ok{true};
inline std::atomic<int> calls{0};
inline std::atomic<int> checks{0};
inline std::atomic<int> failures_remaining{0};
inline std::atomic<bool> session_available{true};
// Models the real SDK: a session handle survives heartbeat failure until close().
inline std::atomic<bool> live_session{false};
inline std::atomic<int> inits{0};
inline std::atomic<int> closes{0};
inline void set_error_display(ErrorDisplay) {}
inline bool init(const char*, Mode) { ++inits; return init_ok.load(); }
inline bool authenticated() { return live_session.load(); }
inline bool license(const char* key) {
    ++calls;
    // Server refuses a second session while the previous one is still open.
    if (live_session.load()) return false;
    const bool ok = std::string(key) == "TEST-VALID";
    if (ok) live_session = true;
    return ok;
}
inline bool has_subscription() { return subscribed.load(); }
inline OliviaErrorCode last_error_code() { return OliviaErrorCode::Authentication; }
struct Session {
    bool heartbeat() {
        ++checks;
        if (failures_remaining.load() > 0) { --failures_remaining; return false; }
        return heartbeat_ok.load();
    }
    bool has_subscription() { return subscribed.load(); }
};
inline Session* session() { static Session value; return session_available.load() ? &value : nullptr; }
inline void close() { ++closes; live_session = false; }
}
