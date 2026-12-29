#pragma once
#include <cstdint>
#include <chrono>
#include <future>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace skinchanger {
struct BridgeTarget { std::string kind; uint64_t group = 0, skin = 0; };
struct BridgeResult { bool ok = false, uncertain = false; std::string message, report; bool catalog_changed=false; };
struct ArtifactStyle { int level = 1, variant = 0; std::string label; };
struct ArtifactColor { int id = 0; std::string name; };
struct ArtifactChoice { int level = 1, variant = 0, color = -1; };
// The loadout "Aplicar todas" sends, as catalog item IDs, for saving to a config.
struct BridgeSelection {
    std::vector<uint64_t> items;
    std::map<uint64_t, ArtifactChoice> artifacts;
};
class Bridge {
public:
    void init(const std::string& root);
    bool supported(uint64_t item) const;
    bool artifact(uint64_t item) const;
    const std::vector<ArtifactStyle>& styles(uint64_t item) const;
    std::vector<ArtifactColor> colors(uint64_t item) const;
    ArtifactChoice choice(uint64_t item) const;
    bool choose_style(uint64_t item, int level, int variant);
    bool choose_color(uint64_t item, int color);
    bool refresh_colors();
    bool ready() const { return ready_ && !blocked_; }
    bool busy() const { return active_; }
    bool last_ok() const { return last_ok_; }
    const std::string& status() const { return status_; }
    const std::string& report() const { return report_; }
    void remember(uint64_t item);
    BridgeSelection selection() const;
    // Replaces the remembered loadout. Returns how many items were accepted;
    // items without a bridge link in the current catalog are skipped.
    size_t restore_selection(const BridgeSelection& saved);
    bool apply(uint64_t item);
    bool apply_all();
    bool probe();
    bool restore();
    void poll();
    bool maintain_hero(bool enabled);
    bool update_catalog();
    bool reload_targets();
    bool take_catalog_change() { const bool value=catalog_changed_;catalog_changed_=false;return value; }
private:
    void load_colors();
    bool artifact_ready(uint64_t item);
    bool start(const std::vector<std::string>& requests, bool diagnostic = false,
               uint64_t hero = 0, bool maintenance = false);
    static BridgeResult execute(std::string root, std::vector<std::string> requests,
                                bool diagnostic, bool maintenance);
    std::string root_, status_ = "Ponte nao inicializada", report_;
    bool ready_ = false, active_ = false, blocked_ = false, last_ok_ = false;
    std::unordered_map<uint64_t, BridgeTarget> targets_;
    std::map<uint64_t, uint64_t> weapons_;
    std::map<uint64_t, uint64_t> weapon_items_;  // group -> catalog item ID

    uint64_t hero_ = 0, sky_ = 0;
    uint64_t persistent_hero_ = 0, pending_hero_ = 0;
    bool maintenance_ = false;
    bool catalog_changed_ = false;
    std::chrono::steady_clock::time_point next_hero_check_{};
    uint64_t artifact_item_ = 0;
    std::unordered_map<uint64_t,std::vector<ArtifactStyle>> artifact_styles_;
    std::unordered_map<uint64_t,ArtifactChoice> artifact_choices_;
    std::map<uint64_t,std::map<std::string,std::vector<ArtifactColor>>> artifact_colors_;
    std::future<BridgeResult> task_;
};
}
