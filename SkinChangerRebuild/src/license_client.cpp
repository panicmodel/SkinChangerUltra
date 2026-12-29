#include "license_client.h"
#include <auth.hpp>
#include <array>
#include <memory>
#include <string_view>
#include <exception>

namespace skinchanger {
namespace {
struct LicenseKey {
    std::array<char, 256> bytes{};
    ~LicenseKey() { SecureZeroMemory(bytes.data(), bytes.size()); }
};
constexpr int kMaxHeartbeatFailures = 3;
}
LicenseClient::LicenseClient()
    : api_(std::make_unique<KeyAuth::api>("SkinChangerUltra", "OvLexiXFTv", "1.0",
          "https://keyauth.win/api/1.3/", "")) {}
LicenseClient::~LicenseClient() { if (pending_.valid()) pending_.wait(); }
LicenseClient::Result LicenseClient::authenticate(const char* key) {
    try {
        if (!initialized_) {
            api_->init();
            if (!api_->response.success) return {Outcome::Rejected, api_->response.message};
            initialized_ = true;
        }
        api_->license(key);
        if (!api_->response.success || !api_->authenticated())
            return {Outcome::Rejected, api_->response.message.empty() ? "Licenca recusada." : api_->response.message};
        return {Outcome::Accepted, "Licenca validada."};
    } catch (const std::exception& error) {
        return {Outcome::Rejected, error.what()};
    } catch (...) { return {Outcome::Rejected, "Falha ao comunicar com o KeyAuth."}; }
}
LicenseClient::Result LicenseClient::heartbeat() {
    try {
        api_->check();
        if (!api_->response.success || !api_->authenticated())
            return {Outcome::Rejected, api_->response.message.empty() ? "Sessao encerrada." : api_->response.message};
        return {Outcome::Accepted, "Licenca validada."};
    } catch (const std::exception&) {
        return {Outcome::Transient, "Falha ao verificar sessao. Confira sua conexao."};
    } catch (...) { return {Outcome::Transient, "Falha ao verificar sessao."}; }
}
void LicenseClient::submit(const char* key) {
    if (busy() || authenticated_) return;
    const std::string_view input = key ? key : "";
    const auto first = input.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) { status_ = "Digite sua chave de licenca."; return; }
    const auto last = input.find_last_not_of(" \t\r\n");
    const auto length = last - first + 1;
    if (length >= 256) { status_ = "Chave muito longa."; return; }
    auto secret = std::make_shared<LicenseKey>();
    input.copy(secret->bytes.data(), length, first);
    try {
        pending_ = std::async(std::launch::async, [this, secret] { return authenticate(secret->bytes.data()); });
        status_ = "Validando licenca...";
    } catch (const std::exception&) { status_ = "Falha ao iniciar a validacao."; }
}
void LicenseClient::poll(std::chrono::steady_clock::time_point now) {
    if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            const auto result = pending_.get();
            if (result.outcome == Outcome::Accepted) {
                authenticated_ = true; heartbeat_failures_ = 0; status_ = result.message;
            } else if (result.outcome == Outcome::Transient && authenticated_ && ++heartbeat_failures_ < kMaxHeartbeatFailures) {
                status_ = result.message;
            } else {
                authenticated_ = false; heartbeat_failures_ = 0; status_ = result.message;
            }
        } catch (const std::exception&) { authenticated_ = false; status_ = "Falha na comunicacao."; }
        next_check_ = now + std::chrono::seconds(60);
    }
    if (authenticated_ && !busy() && now >= next_check_) {
        try { pending_ = std::async(std::launch::async, [this] { return heartbeat(); }); }
        catch (const std::exception&) { authenticated_ = false; status_ = "Falha ao verificar sessao."; }
    }
}
}
