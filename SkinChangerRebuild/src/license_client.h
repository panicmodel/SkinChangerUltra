#pragma once
#include <chrono>
#include <future>
#include <memory>
#include <string>
namespace KeyAuth { class api; }
namespace skinchanger {
class LicenseClient {
public:
    LicenseClient();
    ~LicenseClient();
    LicenseClient(const LicenseClient&) = delete;
    LicenseClient& operator=(const LicenseClient&) = delete;
    void submit(const char* key);
    void poll(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
    bool authenticated() const { return authenticated_; }
    bool busy() const { return pending_.valid(); }
    const std::string& status() const { return status_; }
private:
    enum class Outcome { Accepted, Rejected, Transient };
    struct Result { Outcome outcome; std::string message; };
    Result authenticate(const char* key);
    Result heartbeat();
    std::unique_ptr<KeyAuth::api> api_;
    bool initialized_ = false;
    bool authenticated_ = false;
    int heartbeat_failures_ = 0;
    std::string status_;
    std::future<Result> pending_;
    std::chrono::steady_clock::time_point next_check_{};
};
}
