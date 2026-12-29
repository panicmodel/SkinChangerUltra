#include "ui.h"
#include "imgui.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
void require(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
int main() {
    const auto dir=fs::temp_directory_path()/
        ("skinchanger-ui-"+std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    try {
        skinchanger::ui::Context menu;
        std::ofstream(dir/"favorites.cfg")<<"123\ninvalid\n-1\n18446744073709551616\n456\n";
        skinchanger::ui::load_settings(menu,dir.string());
        require(menu.state.favorites.size()==2 && menu.state.favorites.count(456),
                "bad favorite row stopped parsing or created invalid IDs");
        std::ofstream(dir/"favorites.cfg")<<"789\n";
        skinchanger::ui::load_settings(menu,dir.string());
        require(menu.state.favorites.size()==1 && menu.state.favorites.count(789),
                "settings reload kept obsolete favorites");
        menu.state.menu_key=0x76;
        skinchanger::ui::save_settings(menu,dir.string());
        skinchanger::ui::Context reloaded;
        skinchanger::ui::load_settings(reloaded,dir.string());
        require(reloaded.state.favorites==menu.state.favorites && reloaded.state.menu_key==0x76,
                "settings roundtrip failed");
        SetFileAttributesW((dir/"favorites.cfg").c_str(),FILE_ATTRIBUTE_READONLY);
        menu.state.favorites.clear();
        skinchanger::ui::save_settings(menu,dir.string());
        SetFileAttributesW((dir/"favorites.cfg").c_str(),FILE_ATTRIBUTE_NORMAL);
        skinchanger::ui::load_settings(reloaded,dir.string());
        require(reloaded.state.favorites.count(789),"failed save destroyed old favorites");
        for(const auto& item:fs::directory_iterator(dir))
            require(item.path().extension()!=".tmp","failed save left temporary file");
        std::cout<<"PASS: invalid favorite rows, reload, roundtrip and failed-save preservation\n";

        ImGui::CreateContext();
        auto& io=ImGui::GetIO();io.IniFilename=nullptr;
        io.DisplaySize=ImVec2(780,640);io.DeltaTime=1.f/60.f;
        menu.font_regular=menu.font_medium=menu.font_semibold=menu.font_small=io.Fonts->AddFontDefault();
        io.Fonts->Build();skinchanger::ui::apply_style();
        skinchanger::WeaponEntry entry;entry.name="Test weapon";
        skinchanger::SkinItem skin;skin.item_id=123;skin.name="Test skin";skin.is_new=true;
        entry.skins.push_back(skin);menu.catalog.entries.push_back(entry);
        menu.catalog.build_indices();menu.state.active_tab=0;
        menu.state.selected_item_id=999;menu.state.selected_card_key="old-selection";
        ImGui::NewFrame();skinchanger::ui::render(menu,io.DeltaTime);ImGui::EndFrame();
        require(menu.state.selected_item_id==0 && menu.state.selected_card_key.empty(),
                "automatic weapon selection kept old card");
        menu.state.active_tab=7;menu.state.selected_hero=999;
        menu.state.selected_item_id=123;menu.state.selected_card_key="old-hero";
        ImGui::NewFrame();skinchanger::ui::render(menu,io.DeltaTime);ImGui::EndFrame();
        require(menu.state.selected_item_id==0 && menu.state.selected_card_key.empty(),
                "empty hero list kept old card");
        ImGui::DestroyContext();
        std::cout<<"PASS: stale weapon and hero card selections cleared\n";
    } catch(const std::exception& error) {
        std::cerr<<"FAIL: "<<error.what()<<'\n';
        return 1;
    }
    fs::remove_all(dir);
    return 0;
}
