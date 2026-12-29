#pragma once
#include <cfloat>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include "ui.h"
#include "imgui.h"
#include "license_client.h"
#include "saved_login.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif

namespace skinchanger::ui {

// Key-only login: intro fade, optional saved key (DPAPI), and a short
// "Iniciando" animation after the key is accepted, before the menu opens.
class LicenseScreen {
public:
    static constexpr int width = 420;
    static constexpr int height = 320;
    static constexpr float kStartDuration = 1.6f;

    ~LicenseScreen() {
        SecureZeroMemory(key_, sizeof(key_));
        SecureZeroMemory(saved_, sizeof(saved_));
        SecureZeroMemory(pending_, sizeof(pending_));
    }

    // Reads the saved key; when present the first update() logs in with it.
    void load_saved(const std::string& settings_dir) {
        path_ = saved_login_path(settings_dir);
        has_saved_ = load_license_key(path_, saved_, sizeof(saved_));
        remember_ = has_saved_;
        auto_login_ = has_saved_;
        toggle_anim_ = remember_ ? 1.0f : 0.0f;
    }

    // While true the login window stays up instead of the menu.
    bool showing(const LicenseClient& license) const {
        return !license.authenticated() || phase_ == Phase::Starting;
    }

    // Returns true on the frame the key was accepted.
    bool update(LicenseClient& license, float dt) {
        time_ += dt;
        intro_ = intro_ + dt * 2.6f > 1.0f ? 1.0f : intro_ + dt * 2.6f;
        if (auto_login_ && !license.busy() && !license.authenticated()) {
            auto_login_ = false;
            auto_attempt_label_ = true;
            submit(license, saved_);
        }
        const bool authenticated = license.authenticated();
        bool accepted = false;
        if (authenticated && !was_authenticated_) {
            if (awaiting_ && remember_) {
                if (save_license_key(path_, pending_)) {
                    std::memcpy(saved_, pending_, sizeof(saved_));
                    has_saved_ = true;
                }
            }
            phase_ = Phase::Starting;
            start_time_ = 0.0f;
            accepted = true;
        }
        if (awaiting_ && (authenticated || !license.busy())) {
            awaiting_ = false;
            SecureZeroMemory(pending_, sizeof(pending_));
        }
        if (!authenticated && was_authenticated_) { phase_ = Phase::Login; intro_ = 0.0f; }
        if (phase_ == Phase::Starting) {
            start_time_ += dt;
            if (start_time_ >= kStartDuration) phase_ = Phase::Done;
        }
        was_authenticated_ = authenticated;
        return accepted;
    }

    void render(Context& context, LicenseClient& license) {
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(width, height));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, kRound);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
        ImGui::Begin("##license", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);

        float alpha = ease(intro_);
        if (phase_ == Phase::Starting && start_time_ > kStartDuration - 0.3f)
            alpha *= (kStartDuration - start_time_) / 0.3f;
        if (alpha < 0.0f) alpha = 0.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);

        auto* draw = ImGui::GetWindowDrawList();
        draw_background(draw);
        if (phase_ == Phase::Starting) render_starting(context, draw);
        else render_login(context, license, draw);

        ImGui::PopStyleVar();
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
    }

private:
    enum class Phase { Login, Starting, Done };
    static constexpr float kRound = 16.0f;
    static constexpr float kPi = 3.14159265f;

    static float ease(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
    static ImU32 rgba(int r, int g, int b, int a = 255) {
        return ImGui::GetColorU32(ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f));
    }
    static void text_center(ImDrawList* draw, ImFont* font, float y, ImU32 color, const char* text) {
        const ImVec2 size = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text);
        draw->AddText(font, font->FontSize, ImVec2(std::floor((width - size.x) * 0.5f), y), color, text);
    }
    static void spinner(ImDrawList* draw, ImVec2 center, float radius, float thickness, ImU32 color, float t) {
        const float start = t * 5.5f;
        const float sweep = kPi * (1.0f + 0.5f * std::sin(t * 2.2f));
        draw->PathArcTo(center, radius, start, start + sweep, 32);
        draw->PathStroke(color, 0, thickness);
    }
    // Soft radial glow built from stacked translucent discs.
    static void glow(ImDrawList* draw, ImVec2 center, float radius, int r, int g, int b, int peak) {
        constexpr int kLayers = 14;
        for (int i = 0; i < kLayers; ++i) {
            const float k = 1.0f - static_cast<float>(i) / kLayers;
            draw->AddCircleFilled(center, radius * k, rgba(r, g, b, peak / kLayers + 1), 48);
        }
    }

    void draw_background(ImDrawList* draw) const {
        const ImVec2 a(0, 0), b(width, height);
        draw->AddRectFilled(a, b, rgba(13, 12, 17, 250), kRound);
        draw->PushClipRect(a, b, true);
        // Glows stay clear of the rounded corners (centre +-40, radius 130).
        glow(draw, ImVec2(width * 0.5f + std::sin(time_ * 0.6f) * 40.0f, -30.0f), 130.0f, 200, 24, 40, 70);
        glow(draw, ImVec2(width * 0.5f - std::sin(time_ * 0.45f) * 40.0f, height + 40.0f), 120.0f, 90, 20, 120, 45);
        draw->PopClipRect();
        // Accent line at the top edge, fading to both sides.
        const float y = 1.0f, mid = width * 0.5f, half = 120.0f;
        draw->AddRectFilledMultiColor(ImVec2(mid - half, y), ImVec2(mid, y + 2),
            rgba(220, 30, 50, 0), rgba(220, 30, 50, 220), rgba(220, 30, 50, 220), rgba(220, 30, 50, 0));
        draw->AddRectFilledMultiColor(ImVec2(mid, y), ImVec2(mid + half, y + 2),
            rgba(220, 30, 50, 220), rgba(220, 30, 50, 0), rgba(220, 30, 50, 0), rgba(220, 30, 50, 220));
        draw->AddRect(a, b, rgba(255, 255, 255, 22), kRound, 0, 1.0f);
    }

    void submit(LicenseClient& license, const char* key) {
        std::strncpy(pending_, key, sizeof(pending_) - 1);
        pending_[sizeof(pending_) - 1] = 0;
        license.submit(pending_);
        awaiting_ = true;
    }

    void render_login(Context& context, LicenseClient& license, ImDrawList* draw) {
        const float slide = (1.0f - ease(intro_)) * 14.0f;
        const bool busy = license.busy();

        if (context.logo) {
            const float lw = 40.0f, lh = 51.0f, lx = (width - lw) * 0.5f, ly = 24.0f + slide;
            draw->AddImage(reinterpret_cast<ImTextureID>(context.logo), ImVec2(lx, ly),
                ImVec2(lx + lw, ly + lh), ImVec2(0, 0), ImVec2(1, 1), rgba(255, 255, 255));
        }
        text_center(draw, context.font_login_title, 84.0f + slide, rgba(240, 240, 246), "Ultra Project");
        text_center(draw, context.font_login_small, 118.0f + slide, rgba(150, 148, 165),
            busy && auto_attempt_label_ ? "Entrando com a chave salva..." : "Entre com sua chave de licenca");

        // Close
        {
            const ImVec2 p(width - 38.0f, 12.0f);
            ImGui::SetCursorPos(p);
            if (ImGui::InvisibleButton("##close", ImVec2(26, 26))) context.state.unload_requested = true;
            const bool hot = ImGui::IsItemHovered();
            if (hot) draw->AddRectFilled(p, ImVec2(p.x + 26, p.y + 26), rgba(255, 255, 255, 18), 7.0f);
            const ImU32 c = hot ? rgba(240, 70, 85) : rgba(140, 138, 150);
            draw->AddLine(ImVec2(p.x + 8, p.y + 8), ImVec2(p.x + 18, p.y + 18), c, 1.6f);
            draw->AddLine(ImVec2(p.x + 18, p.y + 8), ImVec2(p.x + 8, p.y + 18), c, 1.6f);
        }

        // Key field
        const float field_x = 30.0f, field_w = width - 60.0f;
        ImGui::PushFont(context.font_login);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14, 11));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(22, 20, 28, 255));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(26, 24, 33, 255));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(26, 24, 33, 255));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(48, 45, 58, 255));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 235, 242, 255));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(105, 103, 118, 255));
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, IM_COL32(200, 30, 50, 110));
        ImGui::SetCursorPos(ImVec2(field_x, 150.0f + slide));
        ImGui::BeginDisabled(busy);
        ImGui::SetNextItemWidth(field_w);
        const char* hint = has_saved_ ? "Chave salva (deixe vazio para usar)" : "APP-XXXX-XXXX-XXXX";
        bool submitted = ImGui::InputTextWithHint("##license_key", hint, key_, sizeof(key_),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemActive()) {
            const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
            draw->AddRect(mn, mx, rgba(215, 35, 55, 200), 10.0f, 0, 1.5f);
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(3);
        ImGui::PopFont();

        // "Salvar login" switch
        {
            const ImVec2 p(field_x, 204.0f + slide);
            ImGui::SetCursorPos(p);
            ImGui::BeginDisabled(busy);
            if (ImGui::InvisibleButton("##remember", ImVec2(150, 20))) {
                remember_ = !remember_;
                if (!remember_) {
                    forget_license_key(path_);
                    SecureZeroMemory(saved_, sizeof(saved_));
                    has_saved_ = false;
                }
            }
            const bool hot = ImGui::IsItemHovered();
            ImGui::EndDisabled();
            const float target = remember_ ? 1.0f : 0.0f;
            toggle_anim_ += (target - toggle_anim_) * (ImGui::GetIO().DeltaTime * 14.0f > 1.0f ? 1.0f : ImGui::GetIO().DeltaTime * 14.0f);
            const ImVec2 t0(p.x, p.y + 2), t1(p.x + 32, p.y + 18);
            const int tr = static_cast<int>(48 + (205 - 48) * toggle_anim_);
            const int tg = static_cast<int>(45 + (30 - 45) * toggle_anim_);
            const int tb = static_cast<int>(58 + (50 - 58) * toggle_anim_);
            draw->AddRectFilled(t0, t1, rgba(tr, tg, tb), 8.0f);
            draw->AddCircleFilled(ImVec2(t0.x + 8 + 16 * toggle_anim_, t0.y + 8), 6.0f, rgba(245, 245, 250), 20);
            draw->AddText(context.font_login_small, context.font_login_small->FontSize,
                ImVec2(p.x + 42, p.y + 2), hot ? rgba(235, 235, 242) : rgba(185, 183, 198), "Salvar login");
        }

        // Enter button
        {
            const ImVec2 p(field_x, 238.0f + slide), s(field_w, 42.0f);
            ImGui::SetCursorPos(p);
            ImGui::BeginDisabled(busy);
            const bool clicked = ImGui::InvisibleButton("##enter", s);
            ImGui::EndDisabled();
            const bool hot = ImGui::IsItemHovered() && !busy;
            const bool held = ImGui::IsItemActive();
            const float target = held ? 1.0f : (hot ? 0.6f : 0.0f);
            button_anim_ += (target - button_anim_) * (ImGui::GetIO().DeltaTime * 12.0f > 1.0f ? 1.0f : ImGui::GetIO().DeltaTime * 12.0f);
            const ImVec2 q(p.x + s.x, p.y + s.y);
            const int base_r = static_cast<int>(170 + 50 * button_anim_);
            draw->AddRectFilled(p, q, rgba(base_r, 26, 44, busy ? 170 : 255), 10.0f);
            draw->AddRectFilledMultiColor(ImVec2(p.x + 10, p.y + 1), ImVec2(q.x - 10, p.y + s.y * 0.5f),
                rgba(255, 255, 255, 26), rgba(255, 255, 255, 26), rgba(255, 255, 255, 0), rgba(255, 255, 255, 0));
            ImFont* font = context.font_login;
            if (busy) {
                const char* label = "Validando...";
                const ImVec2 ts = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, label);
                const float total = 18.0f + 10.0f + ts.x;
                const float x0 = p.x + (s.x - total) * 0.5f;
                spinner(draw, ImVec2(x0 + 9, p.y + s.y * 0.5f), 8.0f, 2.2f, rgba(255, 255, 255, 230), time_);
                draw->AddText(font, font->FontSize, ImVec2(x0 + 28, p.y + (s.y - ts.y) * 0.5f), rgba(255, 255, 255), label);
            } else {
                const char* label = "Entrar";
                const ImVec2 ts = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, label);
                draw->AddText(font, font->FontSize, ImVec2(p.x + (s.x - ts.x) * 0.5f, p.y + (s.y - ts.y) * 0.5f),
                    rgba(255, 255, 255), label);
            }
            if (!busy && (clicked || submitted)) {
                if (key_[0]) { auto_attempt_label_ = false; submit(license, key_); }
                else if (has_saved_) { auto_attempt_label_ = true; submit(license, saved_); }
                else license.submit("");   // produces "Digite sua chave de licenca."
                SecureZeroMemory(key_, sizeof(key_));
            }
        }

        // Status
        const std::string& status = license.status();
        if (!status.empty()) {
            const bool error = !busy && !license.authenticated();
            ImFont* font = context.font_login_small;
            const float wrap = width - 60.0f;
            const ImVec2 ts = font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, status.c_str());
            const float x = ts.x < wrap ? (width - ts.x) * 0.5f : 30.0f;
            draw->AddText(font, font->FontSize, ImVec2(x, 290.0f + slide),
                error ? rgba(240, 90, 100) : rgba(160, 158, 175), status.c_str(), nullptr, wrap);
        }
    }

    void render_starting(Context& context, ImDrawList* draw) const {
        const float t = start_time_;
        const ImVec2 center(width * 0.5f, 92.0f);
        // Ring + logo pulse
        draw->AddCircle(center, 46.0f, rgba(255, 255, 255, 18), 64, 3.0f);
        spinner(draw, center, 46.0f, 3.0f, rgba(225, 35, 55), time_ * 1.3f);
        const float pulse = 1.0f + 0.05f * std::sin(t * 7.0f);
        if (context.logo) {
            const float lw = 34.0f * pulse, lh = 43.5f * pulse;
            draw->AddImage(reinterpret_cast<ImTextureID>(context.logo),
                ImVec2(center.x - lw * 0.5f, center.y - lh * 0.5f), ImVec2(center.x + lw * 0.5f, center.y + lh * 0.5f),
                ImVec2(0, 0), ImVec2(1, 1), rgba(255, 255, 255));
        }

        static const char* kDots[] = {"Iniciando", "Iniciando.", "Iniciando..", "Iniciando..."};
        text_center(draw, context.font_login_title, 160.0f, rgba(240, 240, 246),
            kDots[static_cast<int>(time_ * 3.0f) % 4]);
        text_center(draw, context.font_login_small, 196.0f, rgba(120, 220, 150), "Licenca validada");

        // Progress bar
        const float bar_w = width - 120.0f, x0 = 60.0f, y0 = 236.0f;
        float progress = ease(t / (kStartDuration - 0.3f));
        if (progress > 1.0f) progress = 1.0f;
        draw->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + bar_w, y0 + 6), rgba(255, 255, 255, 20), 3.0f);
        if (progress > 0.01f) {
            draw->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x0 + bar_w * progress, y0 + 6),
                rgba(160, 20, 40), rgba(235, 45, 65), rgba(235, 45, 65), rgba(160, 20, 40));
            glow(draw, ImVec2(x0 + bar_w * progress, y0 + 3), 10.0f, 255, 60, 80, 90);
        }
    }

    std::filesystem::path path_;
    char key_[256] = {};
    char saved_[256] = {};
    char pending_[256] = {};
    bool has_saved_ = false;
    bool remember_ = false;
    bool auto_login_ = false;
    bool auto_attempt_label_ = false;
    bool awaiting_ = false;
    bool was_authenticated_ = false;
    Phase phase_ = Phase::Login;
    float time_ = 0.0f;
    float intro_ = 0.0f;
    float start_time_ = 0.0f;
    float toggle_anim_ = 0.0f;
    float button_anim_ = 0.0f;
};

} // namespace skinchanger::ui
