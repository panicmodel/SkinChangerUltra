#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "bridge.h"
#include "../SkinChangerRebuild/third_party/json.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using Json = nlohmann::json;
namespace fs = std::filesystem;
static void wait(skinchanger::Bridge& bridge) {
    const auto limit = GetTickCount64() + 10000;
    while (bridge.busy() && GetTickCount64() < limit) { bridge.poll(); Sleep(5); }
    assert(!bridge.busy());
}
int main(int argc, char** argv) {
    if (argc == 4) {
        Json request; std::ifstream(argv[2]) >> request;
        const fs::path base = fs::path(argv[3]).parent_path().parent_path();
        std::string mode; std::ifstream(base/"fixture_mode.txt") >> mode;
        if (mode == "missing") return 7;
        if (mode == "invalid") { std::ofstream(argv[3]) << "{"; return 0; }
        if (mode == "uncertain") {
            std::ofstream(argv[3]) << Json{{"ok",false},{"message","Estado incerto; reinicie o jogo"}};
            return 0;
        }
        if (request.at("action") == "apply") {
            assert(request.at("group").is_number_unsigned() || request.at("group").is_number_integer());
            assert(request.at("skin").get<uint64_t>() > 0);
        }
        std::ofstream(argv[3]) << Json{{"ok",true},{"message","fixture-confirmada"},{"received",request},
            {"catalog_changed",request.at("action")=="catalog_update"}};
        return 0;
    }
    assert(argc == 2);
    const fs::path base = fs::absolute(argv[1]);
    fs::create_directories(base/"backend/imgui_menu/bridge_runtime");
    fs::create_directories(base/"data");
    wchar_t self[32768] = {}; GetModuleFileNameW(nullptr,self,32768);
    fs::copy_file(self,base/"backend/imgui_menu/bridge_runtime/UltraBridge.exe",fs::copy_options::overwrite_existing);
    std::ofstream(base/"backend/imgui_menu/ponte.py") << "# fixture\n";
    std::ofstream(base/"backend/fixture_mode.txt") << "normal";
    std::ofstream(base/"data/bridge_targets.json") << Json{
        {"5000000001",{{"kind","weapon"},{"group",40},{"skin",101199014}}},
        {"5000000002",{{"kind","hero"},{"group",101},{"skin",3001010001ULL}}},
        {"5000000003",{{"kind","sky"},{"group",0},{"skin",6160000041ULL}}},
        {"6000000001",{{"kind","weapon"},{"group",888888},{"skin",91000003}}},
        {"6000000002",{{"kind","weapon"},{"group",888888},{"skin",91000002}}},
        {"6000000003",{{"kind","weapon"},{"group",888888},{"skin",91000001}}}};
    Json definitions=Json::object(),families=Json::object();
    for(int i=1;i<=3;++i){
        const auto key=std::to_string(91000000+i);
        definitions[key]={{"styles",{{"1:0",{{"label","Padrao"}}},{"2:99",{{"label","Variante"}}}}}};
        families[key]={{"models",{{"2:99",Json::array({{{"set_id",i*10},{"name","Cor da familia"}}})}}}};
    }
    std::ofstream(base/"backend/heirloom_catalog.json")<<definitions;
    std::ofstream(base/"backend/raze_cores.json")<<Json{{"ok",true},{"families",families}};
    skinchanger::Bridge bridge; bridge.init(base.string());
    assert(bridge.ready()); assert(!bridge.supported(123)); assert(!bridge.apply(123));
    assert(!bridge.apply_all());
    assert(bridge.apply(5000000001ULL)); assert(!bridge.apply(5000000002ULL)); wait(bridge);
    assert(bridge.last_ok());
    Json result; std::ifstream(bridge.report()) >> result;
    assert(result.at("received").at("group") == 40);
    assert(result.at("received").at("skin") == 101199014);
    assert(bridge.apply(5000000002ULL));wait(bridge);assert(bridge.last_ok());
    std::ifstream(bridge.report())>>result;
    assert(result["received"]["kind"]=="hero"&&result["received"]["cross_hero"]==true);
    const auto hero_status = bridge.status();
    assert(bridge.update_catalog()); wait(bridge);
    assert(bridge.take_catalog_change());
    assert(!bridge.take_catalog_change());
    assert(bridge.reload_targets());
    assert(!bridge.maintain_hero(true));
    Sleep(4100);
    assert(!bridge.maintain_hero(false));
    assert(bridge.maintain_hero(true));
    assert(!bridge.maintain_hero(true));
    wait(bridge);
    assert(bridge.last_ok() && bridge.status() == hero_status);
    bool maintenance_found = false;
    for (const auto& entry : fs::directory_iterator(base/"backend/sessions")) {
        if (entry.path().filename().string().find("_request.json") == std::string::npos) continue;
        Json job; std::ifstream(entry.path()) >> job;
        if (job.value("maintain", false)) {
            assert(job["kind"] == "hero" && job["cross_hero"] == true);
            assert(job["skin"] == 3001010001ULL);
            maintenance_found = true;
        }
    }
    assert(maintenance_found);
    std::ofstream(base/"backend/fixture_mode.txt") << "missing";
    Sleep(4100);
    assert(bridge.maintain_hero(true)); wait(bridge);
    assert(!bridge.last_ok() && bridge.status().find("sem resposta JSON") != std::string::npos);
    std::ofstream(base/"backend/fixture_mode.txt") << "normal";
    assert(bridge.restore()); wait(bridge);
    Sleep(4100);
    assert(!bridge.maintain_hero(true));
    for (uint64_t id : {5000000001ULL,5000000002ULL,5000000003ULL}) bridge.remember(id);
    assert(bridge.apply_all()); wait(bridge); assert(bridge.last_ok());
    std::ifstream(bridge.report()) >> result;
    assert(result.at("received").at("params").at("id") == 6160000041ULL);
    for(uint64_t id:{6000000001ULL,6000000002ULL,6000000003ULL}) {
        assert(bridge.artifact(id));assert(bridge.choose_style(id,1,0));
        assert(bridge.apply(id));wait(bridge);assert(bridge.last_ok());
        std::ifstream(bridge.report())>>result;
        assert(result["received"]["level"]==1&&result["received"]["variant"]==0&&result["received"]["color_set"]==0);
    }
    assert(bridge.choose_style(6000000002ULL,2,99));
    assert(!bridge.apply(6000000002ULL));
    assert(!bridge.choose_color(6000000002ULL,30));
    assert(bridge.choose_color(6000000002ULL,20));
    assert(bridge.apply(6000000002ULL));wait(bridge);assert(bridge.last_ok());
    std::ifstream(bridge.report())>>result;
    assert(result["received"]["skin"]==91000002&&result["received"]["level"]==2&&result["received"]["variant"]==99&&result["received"]["color_set"]==20);
    bridge.remember(6000000002ULL);bridge.remember(5000000001ULL);
    assert(bridge.apply_all());wait(bridge);assert(bridge.last_ok());
    bool artifact_batch=false;
    for(const auto& entry:fs::directory_iterator(base/"backend/sessions")) {
        if(entry.path().filename().string().find("_request.json")==std::string::npos)continue;
        Json job;std::ifstream(entry.path())>>job;
        if(job.value("action","")=="apply_all"&&job.contains("raze")) {
            assert(job["selection"]["888888"]==91000002&&job["raze"]["color_set"]==20);artifact_batch=true;
        }
    }
    assert(artifact_batch);
    std::ofstream(base/"backend/fixture_mode.txt") << "missing";
    assert(bridge.apply(5000000001ULL)); wait(bridge); assert(!bridge.last_ok());
    assert(bridge.status().find("sem resposta JSON") != std::string::npos);
    std::ofstream(base/"backend/fixture_mode.txt") << "invalid";
    assert(bridge.apply(5000000001ULL)); wait(bridge); assert(!bridge.last_ok());
    std::ofstream(base/"backend/fixture_mode.txt") << "uncertain";
    assert(bridge.apply(5000000001ULL)); wait(bridge);
    assert(!bridge.ready()); assert(!bridge.apply(5000000001ULL));
    std::cout << "OK: transporte, tres artefatos, nivel/variante/cor, isolamento de paletas, lote e falhas.\n";
}
