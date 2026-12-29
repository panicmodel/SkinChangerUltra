#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "bridge.h"
#include "../third_party/json.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <algorithm>

namespace skinchanger {
using Json = nlohmann::json;
namespace fs = std::filesystem;
namespace {
std::wstring quote(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }
Json request(const BridgeTarget& t) {
    if (t.kind == "sky") return {{"action","extension"},{"operation","apply"},
        {"params",{{"category","ceus"},{"id",t.skin}}}};
    Json result={{"action","apply"},{"kind",t.kind},{"group",t.group},{"skin",t.skin}};
    if(t.kind=="hero")result["cross_hero"]=true;
    return result;
}
}
void Bridge::init(const std::string& root) {
    root_ = root;
    targets_.clear(); ready_ = false;
    persistent_hero_ = 0;
    try {
        std::ifstream stream(fs::path(root) / "data/bridge_targets.json");
        Json links; stream >> links;
        for (auto it = links.begin(); it != links.end(); ++it)
            targets_[std::stoull(it.key())] = {it.value().at("kind").get<std::string>(),
                it.value().at("group").get<uint64_t>(), it.value().at("skin").get<uint64_t>()};
        std::ifstream input(fs::path(root)/"backend/heirloom_catalog.json");
        const auto artifacts=Json::parse(input,nullptr,false);
        if(artifacts.is_object())for(auto it=artifacts.begin();it!=artifacts.end();++it){
            auto& list=artifact_styles_[std::stoull(it.key())];
            for(auto style=it.value().at("styles").begin();style!=it.value().at("styles").end();++style){
                const auto split=style.key().find(':');
                list.push_back({std::stoi(style.key().substr(0,split)),std::stoi(style.key().substr(split+1)),style.value().value("label",style.key())});
            }
            std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.level!=b.level?a.level<b.level:a.variant<b.variant;});
        }
        load_colors();
        ready_ = fs::exists(fs::path(root)/"backend/imgui_menu/bridge_runtime/UltraBridge.exe") &&
                 fs::exists(fs::path(root)/"backend/imgui_menu/ponte.py");
        status_ = ready_ ? "Ponte pronta; escolha uma skin" : "Arquivos da ponte ausentes";
    } catch (const std::exception&) { status_ = "Mapa de IDs da ponte ausente ou invalido"; }
}
bool Bridge::supported(uint64_t item) const { return targets_.count(item) != 0; }
bool Bridge::reload_targets() {
    try {
        std::ifstream input(fs::path(root_)/"data/bridge_targets.json");
        Json links; input >> links;
        if (!links.is_object() || links.empty()) throw std::runtime_error("Mapa vazio");
        std::unordered_map<uint64_t,BridgeTarget> targets;
        for (auto it=links.begin();it!=links.end();++it)
            targets[std::stoull(it.key())]={it.value().at("kind").get<std::string>(),
                it.value().at("group").get<uint64_t>(),it.value().at("skin").get<uint64_t>()};
        targets_.swap(targets);
        return true;
    } catch (const std::exception&) {
        status_="Falha ao recarregar os vinculos; reabra o menu.";
        return false;
    }
}
bool Bridge::update_catalog() { return start({"{\"action\":\"catalog_update\"}"}); }
bool Bridge::artifact(uint64_t item) const {
    const auto t=targets_.find(item);
    return t!=targets_.end()&&t->second.kind=="weapon"&&t->second.group==888888&&artifact_styles_.count(t->second.skin);
}
const std::vector<ArtifactStyle>& Bridge::styles(uint64_t item) const {
    static const std::vector<ArtifactStyle> empty;
    return artifact(item)?artifact_styles_.at(targets_.at(item).skin):empty;
}
ArtifactChoice Bridge::choice(uint64_t item) const {
    const auto it=artifact_choices_.find(item);
    return it==artifact_choices_.end()?ArtifactChoice{}:it->second;
}
std::vector<ArtifactColor> Bridge::colors(uint64_t item) const {
    if(!artifact(item))return {};
    const auto selected=choice(item);
    if(selected.level==1)return {{0,"Padrao original"}};
    const auto family=artifact_colors_.find(targets_.at(item).skin);
    if(family==artifact_colors_.end())return {};
    const auto model=family->second.find(std::to_string(selected.level)+":"+std::to_string(selected.variant));
    return model==family->second.end()?std::vector<ArtifactColor>{}:model->second;
}
bool Bridge::choose_style(uint64_t item,int level,int variant) {
    if(!artifact(item))return false;
    const auto& options=styles(item);
    if(std::none_of(options.begin(),options.end(),[&](const auto& s){return s.level==level&&s.variant==variant;})) {
        status_="Nivel ou variante fora do catalogo deste artefato";return false;
    }
    auto old=choice(item);
    if(old.level!=level||old.variant!=variant||!artifact_choices_.count(item))
        artifact_choices_[item]={level,variant,level==1?0:-1};
    return true;
}
bool Bridge::choose_color(uint64_t item,int color) {
    const auto options=colors(item);
    if(std::none_of(options.begin(),options.end(),[&](const auto& c){return c.id==color;})) {
        status_="Cor nao confirmada para este artefato/nivel";return false;
    }
    artifact_choices_[item].color=color;return true;
}
void Bridge::load_colors() {
    std::ifstream input(fs::path(root_)/"backend/raze_cores.json");
    const auto data=Json::parse(input,nullptr,false);
    if(!data.is_object()||!data.contains("families")||!data["families"].is_object())return;
    artifact_colors_.clear();
    for(auto family=data["families"].begin();family!=data["families"].end();++family){
        auto& models=artifact_colors_[std::stoull(family.key())];
        for(auto model=family.value().at("models").begin();model!=family.value().at("models").end();++model)
            for(const auto& color:model.value())models[model.key()].push_back({color.at("set_id").get<int>(),color.at("name").get<std::string>()});
    }
}
bool Bridge::artifact_ready(uint64_t item) {
    auto selected=choice(item);
    if(!choose_style(item,selected.level,selected.variant))return false;
    selected=choice(item);
    if(selected.color<0){status_="Escolha a cor; use Atualizar cores se a lista estiver vazia";return false;}
    return choose_color(item,selected.color);
}
bool Bridge::refresh_colors(){return start({"{\"action\":\"raze_colors\"}"});}
void Bridge::remember(uint64_t item) {
    const auto it = targets_.find(item); if (it == targets_.end()) return;
    const auto& t = it->second;
    if (t.kind == "weapon") {
        weapons_[t.group] = t.skin; weapon_items_[t.group] = item;
        if(t.group==888888)artifact_item_=artifact(item)?item:0;
    }
    else if (t.kind == "hero") hero_ = item;
    else if (t.kind == "sky") sky_ = item;
}
BridgeSelection Bridge::selection() const {
    BridgeSelection saved;
    for (const auto& [group, item] : weapon_items_) saved.items.push_back(item);
    if (hero_) saved.items.push_back(hero_);
    if (sky_) saved.items.push_back(sky_);
    for (const auto& [item, choice] : artifact_choices_)
        if (artifact(item)) saved.artifacts[item] = choice;
    return saved;
}
size_t Bridge::restore_selection(const BridgeSelection& saved) {
    weapons_.clear(); weapon_items_.clear();
    hero_ = sky_ = artifact_item_ = 0;
    for (const auto& [item, choice] : saved.artifacts) {
        if (!choose_style(item, choice.level, choice.variant)) continue;
        // A color is only kept when the local color table still lists it.
        if (choice.color >= 0) choose_color(item, choice.color);
    }
    size_t accepted = 0;
    for (const auto item : saved.items) {
        if (!supported(item)) continue;
        remember(item);
        ++accepted;
    }
    return accepted;
}
bool Bridge::apply(uint64_t item) {
    const auto it = targets_.find(item);
    if (it == targets_.end()) { status_ = "Item sem vinculo confirmado na ponte"; return false; }
    if(artifact(item)) {
        if(!artifact_ready(item))return false;
        const auto c=choice(item);auto payload=request(it->second);
        payload["level"]=c.level;payload["variant"]=c.variant;payload["color_set"]=c.color;
        return start({payload.dump()});
    }
    return start({request(it->second).dump()}, false, it->second.kind == "hero" ? item : 0);
}
bool Bridge::apply_all() {
    std::vector<std::string> jobs;
    if (!weapons_.empty()) {
        Json selection = Json::object();
        for (auto [group, skin] : weapons_) selection[std::to_string(group)] = skin;
        Json payload={{"action","apply_all"},{"selection",selection}};
        if(artifact_item_ && selection.contains("888888")) {
            if(!artifact_ready(artifact_item_))return false;
            const auto c=choice(artifact_item_);
            payload["raze"]={{"level",c.level},{"variant",c.variant},{"color_set",c.color}};
        }
        jobs.push_back(payload.dump());
    }
    if (hero_) jobs.push_back(request(targets_.at(hero_)).dump());
    if (sky_) jobs.push_back(request(targets_.at(sky_)).dump());
    if (jobs.empty()) { status_ = "Selecione itens antes de aplicar"; return false; }
    return start(jobs, false, hero_);
}
bool Bridge::probe() { return start({"{}"}, true); }
bool Bridge::restore() {
    if (!start({"{\"action\":\"restore\"}"})) return false;
    persistent_hero_ = 0;
    return true;
}
bool Bridge::maintain_hero(bool enabled) {
    if (!enabled || !persistent_hero_ || !ready() || busy() ||
            std::chrono::steady_clock::now() < next_hero_check_) return false;
    auto payload = request(targets_.at(persistent_hero_));
    payload["maintain"] = true;
    return start({payload.dump()}, false, persistent_hero_, true);
}
bool Bridge::start(const std::vector<std::string>& jobs, bool diagnostic,
                   uint64_t hero, bool maintenance) {
    if (!ready() || busy()) return false;
    try {
        task_ = std::async(std::launch::async, &Bridge::execute, root_, jobs, diagnostic, maintenance);
    } catch (const std::exception& error) {
        status_ = std::string("Erro ao iniciar ponte: ") + error.what();
        return false;
    }
    if (!maintenance)
        status_ = diagnostic ? "Verificando conexao sem aplicar..." : "Aguardando retorno da ponte...";
    maintenance_ = maintenance;
    pending_hero_ = hero;
    if (hero && !maintenance) persistent_hero_ = 0;
    active_ = true;
    if (!maintenance) last_ok_ = false;
    return true;
}
void Bridge::poll() {
    if (!active_ || task_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    try { const auto result = task_.get();
          if (!maintenance_ || !result.ok) { status_ = result.message; report_ = result.report; last_ok_ = result.ok; }
          blocked_ = result.uncertain;
          catalog_changed_ = catalog_changed_ || result.catalog_changed;
          if (result.ok && pending_hero_) persistent_hero_ = pending_hero_;
          if (result.ok && !maintenance_) load_colors(); }
    catch (const std::exception& e) { last_ok_ = false; status_ = std::string("Erro da ponte: ") + e.what(); }
    active_ = false;
    if (pending_hero_ || maintenance_)
        next_hero_check_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    pending_hero_ = 0;
    maintenance_ = false;
}
BridgeResult Bridge::execute(std::string root, std::vector<std::string> jobs,
                             bool diagnostic, bool maintenance) {
    try {
        fs::path base = fs::path(root)/"backend";
        fs::path runtime = base/"imgui_menu/bridge_runtime/UltraBridge.exe";
        fs::path script = diagnostic ? base/"diagnostic/ponte.py" : base/"imgui_menu/ponte.py";
        fs::path sessions = base/"sessions"; fs::create_directories(sessions);
        BridgeResult total; total.ok = true;
        static std::atomic<uint64_t> sequence{0};
        for (size_t i = 0; i < jobs.size(); ++i) {
            const auto id = std::to_string(GetCurrentProcessId()) +
                (maintenance ? "_hero_persistence" : "_" + std::to_string(GetTickCount64()) + "_" + std::to_string(++sequence));
            fs::path input = sessions/(id+"_request.json"), output = sessions/(id+"_result.json");
            // A previous maintenance response must never satisfy a failed new request.
            if (maintenance) fs::remove(output);
            { std::ofstream file(input, std::ios::binary); file << jobs[i];
              if (!file) throw std::runtime_error("Falha ao gravar pedido"); }
            std::wstring command = quote(runtime)+L" "+quote(script)+L" "+quote(input)+L" "+quote(output);
            STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION process{};
            if (!CreateProcessW(runtime.c_str(), command.data(), nullptr, nullptr, FALSE,
                CREATE_NO_WINDOW, nullptr, base.c_str(), &startup, &process))
                throw std::runtime_error("Falha ao iniciar ponte; erro Windows " + std::to_string(GetLastError()));
            CloseHandle(process.hThread);
            const DWORD wait = WaitForSingleObject(process.hProcess, 60000);
            DWORD code = 0; GetExitCodeProcess(process.hProcess, &code); CloseHandle(process.hProcess);
            if (wait != WAIT_OBJECT_0) return {false,true,"Tempo excedido; estado incerto. Reinicie o jogo antes de repetir.",output.string()};
            std::ifstream file(output, std::ios::binary);
            if (!file) return {false,false,"Ponte encerrou sem resposta JSON; codigo " + std::to_string(code),output.string()};
            Json result; file >> result;
            if (!maintenance) fs::copy_file(output, sessions/"last_result.json", fs::copy_options::overwrite_existing);
            const auto message = result.value("message",std::string("Ponte retornou sem mensagem"));
            const bool uncertain = message.find("incerto") != std::string::npos;
            if (code != 0 || !result.value("ok",false)) return {false,uncertain,message,output.string()};
            total.message = message; total.report = output.string();
            total.catalog_changed = total.catalog_changed || result.value("catalog_changed",false);
        }
        return total;
    } catch (const std::exception& e) { return {false,false,std::string("Falha da ponte: ")+e.what(),""}; }
}
}
