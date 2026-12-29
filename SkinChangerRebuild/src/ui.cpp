#include "ui.h"
#include "theme.h"
#include "imgui.h"
#include "application_controls.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <filesystem>
#include <map>
#include <cmath>
#ifdef SKINCHANGER_CATALOG_VIEWER
#include "../viewer/resources.h"
#else
#include <tlhelp32.h>
#include <shlobj.h>
#include "config_store.h"
#endif

namespace skinchanger { namespace ui { namespace {
const ImU32 accent = IM_COL32(255, 0, 0, 255), muted = IM_COL32(132, 134, 151, 255);
void star(ImDrawList* dl, ImVec2 center, float radius, ImU32 color, bool filled) {
    ImVec2 points[10];
    for (int i = 0; i < 10; ++i) {
        const float angle = -1.5707963f + i * 0.6283185f;
        const float r = i % 2 ? radius * .43f : radius;
        points[i] = ImVec2(center.x + std::cos(angle) * r, center.y + std::sin(angle) * r);
    }
    if (filled) {
        for (int i = 0; i < 10; ++i) dl->AddTriangleFilled(center, points[i], points[(i+1)%10], color);
    } else dl->AddPolyline(points, 10, color, ImDrawFlags_Closed, 1);
}
#ifndef SKINCHANGER_CATALOG_VIEWER
void detect_game(Context& c) {
    static DWORD last_scan = 0;
    const DWORD now = GetTickCount();
    if (last_scan && now - last_scan < 2000) return;
    last_scan = now;
    c.state.game_pid = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) do {
        if (_wcsicmp(entry.szExeFile, L"BloodStrike.exe") == 0) { c.state.game_pid = entry.th32ProcessID; break; }
    } while (Process32NextW(snapshot, &entry));
    CloseHandle(snapshot);
}
#endif
bool matches(std::string text, std::string query) {
    for (auto* s : {&text, &query}) std::transform(s->begin(), s->end(), s->begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text.find(query) != std::string::npos;
}
void label(Context& c, ImVec2 p, const std::string& text, ImU32 color, bool compact = false) {
    auto* f = compact ? c.font_small : c.font_medium;
    ImGui::GetWindowDrawList()->AddText(f, f->FontSize, p, color, text.c_str());
}
bool photo(Context& c, int i, ImVec2 a, ImVec2 b) {
    if (i < 0 || !ImGui::IsRectVisible(a, b)) return false;
    float w = float(c.catalog_images.blob_width(i)), h = float(c.catalog_images.blob_height(i));
    if (w <= 0 || h <= 0) return false;
    auto* t = c.catalog_images.blob_texture(i); if (!t) return false;
    float s = std::min((b.x-a.x)/w, (b.y-a.y)/h);
    ImVec2 p(a.x+(b.x-a.x-w*s)/2, a.y+(b.y-a.y-h*s)/2);
    ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(t), p, ImVec2(p.x+w*s,p.y+h*s));
    return true;
}
void icon(Context& c, int tab, ImVec2 a, float width, ImU32 color) {
    auto* dl = ImGui::GetWindowDrawList();
    if (c.tab_icon[tab]) {
        float h=20, w=h*c.tab_icon_w[tab]/std::max(1.f,c.tab_icon_h[tab]);
        if (w > width-12) { h *= (width-12)/w; w=width-12; }
        ImVec2 p(a.x+(width-w)/2,a.y+(29-h)/2);
        dl->AddImage(reinterpret_cast<ImTextureID>(c.tab_icon[tab]),p,ImVec2(p.x+w,p.y+h),ImVec2(0,0),ImVec2(1,1),color);
    } else {
        ImVec2 p(a.x+width/2,a.y+14);
        if (tab==7) {
            dl->AddCircle(ImVec2(p.x,p.y-5),3.5f,color,16,1.1f);
            dl->AddBezierCubic(ImVec2(p.x-7,p.y+8),ImVec2(p.x-7,p.y-2),
                ImVec2(p.x+7,p.y-2),ImVec2(p.x+7,p.y+8),color,1.1f);
        } else {
            dl->AddCircle(ImVec2(p.x+8,p.y-6),7,color,20,2);
            dl->AddLine(ImVec2(p.x-20,p.y+10),ImVec2(p.x+20,p.y+10),color,2);
            dl->AddLine(ImVec2(p.x-14,p.y+3),ImVec2(p.x+10,p.y+3),color,2);
        }
    }
}
void tabs(Context& c) {
    constexpr int order[]={0,1,2,3,4,6,7,5};
    float w=ImGui::GetContentRegionAvail().x/8;
    for (int n=0;n<8;++n) {
        if(n) ImGui::SameLine(0,0);
        ImGui::PushID(n); ImVec2 a=ImGui::GetCursorScreenPos();
        bool selected=c.state.active_tab==order[n];
        if(ImGui::InvisibleButton("tab",ImVec2(w,48))) {
            c.state.active_tab=order[n]; c.state.sel_card=-1;c.state.selected_item_id=0;
            c.state.selected_card_key.clear();c.state.show_camos=false;c.state.artifact_gallery=false;
            c.state.weapon_filter[0]=c.state.skin_filter[0]=0;
        }
        auto* dl=ImGui::GetWindowDrawList();
        if(selected||ImGui::IsItemHovered()) dl->AddRectFilled(a,ImVec2(a.x+w-4,a.y+48),
            selected?IM_COL32(255,0,0,45):IM_COL32(255,255,255,12),6);
        icon(c,order[n],ImVec2(a.x,a.y),w,selected?accent:muted);
        const char* text=kCategoryUpper[order[n]];
        auto* f=c.font_small; auto sz=f->CalcTextSizeA(f->FontSize,1000,0,text);
        label(c,ImVec2(a.x+(w-sz.x)/2,a.y+31),text,selected?accent:muted,true);
        ImGui::PopID();
    }
}
void melee_placeholder(const std::string& name,ImVec2 a,ImVec2 b,ImU32 color) {
    auto* dl=ImGui::GetWindowDrawList();
    ImVec2 p((a.x+b.x)/2,(a.y+b.y)/2);
    if(matches(name,"axe")||matches(name,"machado")) {
        dl->AddLine(ImVec2(p.x-23,p.y+15),ImVec2(p.x+13,p.y-15),color,4);
        ImVec2 shape[]={{p.x+3,p.y-22},{p.x+22,p.y-20},{p.x+27,p.y-4},{p.x+12,p.y+2},{p.x+8,p.y-10}};
        dl->AddConvexPolyFilled(shape,5,color);
    } else if(matches(name,"bat")) {
        dl->AddLine(ImVec2(p.x-24,p.y+12),ImVec2(p.x-10,p.y+5),color,3);
        dl->AddLine(ImVec2(p.x-8,p.y+4),ImVec2(p.x+24,p.y-12),color,9);
        dl->AddCircleFilled(ImVec2(p.x+24,p.y-12),4.5f,color);
    } else {
        ImVec2 blade[]={{p.x-6,p.y-4},{p.x+28,p.y-13},{p.x+15,p.y+2},{p.x-3,p.y+3}};
        dl->AddConvexPolyFilled(blade,4,color);
        dl->AddLine(ImVec2(p.x-7,p.y-7),ImVec2(p.x-2,p.y+8),color,3);
        dl->AddLine(ImVec2(p.x-21,p.y+8),ImVec2(p.x-5,p.y),color,6);
    }
}
struct Card { std::string name; uint64_t id; int image; bool base_portrait = false; std::string preview_kind; int level=-1, variant=-1; bool is_new=false; };
void cards(Context& c,const std::vector<Card>& items) {
    float w=(ImGui::GetContentRegionAvail().x-8)/2;
    int shown=0;
    for(size_t i=0;i<items.size();++i) {
        const auto& x=items[i];
        if(!matches(x.name,c.state.skin_filter) && !matches(std::to_string(x.id),c.state.skin_filter)) continue;
        if(c.state.favorites_only && !c.state.favorites.count(x.id)) continue;
        if(c.state.novidades_only && !x.is_new) continue;
        if(shown++%2) ImGui::SameLine(0,8);
        const std::string key=std::to_string(x.id)+":"+x.name;
        ImGui::PushID(int(i)); ImVec2 a=ImGui::GetCursorScreenPos(),b(a.x+w,a.y+144);
        bool hit=ImGui::InvisibleButton("card",ImVec2(w,144));
        bool selected=c.state.selected_card_key==key;
#ifndef SKINCHANGER_CATALOG_VIEWER
        if(c.bridge.artifact(x.id)&&c.state.selected_item_id==x.id){
            const auto style=c.bridge.choice(x.id);selected=style.level==x.level&&style.variant==x.variant;
        }
#endif
        auto* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(a,b,selected?IM_COL32(49,25,31,255):IM_COL32(23,23,31,255),7);
        if(selected||ImGui::IsItemHovered()) dl->AddRect(a,b,accent,7,0,selected?1.7f:1.f);
#ifndef SKINCHANGER_CATALOG_VIEWER
        if(!c.bridge.supported(x.id)) label(c,ImVec2(a.x+10,a.y+91),"Sem vinculo de aplicacao",IM_COL32(231,166,91,255),true);
#endif
        if(x.base_portrait) label(c,ImVec2(a.x+10,a.y+6),"Retrato do heroi",muted,true);
        else if(x.preview_kind=="family")label(c,ImVec2(a.x+10,a.y+6),"Previa da familia",muted,true);
        else if(x.preview_kind=="texture")label(c,ImVec2(a.x+10,a.y+6),"Textura base",muted,true);
        if(!photo(c,x.image,ImVec2(a.x+10,a.y+23),ImVec2(b.x-10,a.y+102))) {
            if(c.state.active_tab==6)melee_placeholder(x.name,ImVec2(a.x,a.y+27),ImVec2(b.x,a.y+76),IM_COL32(85,87,103,200));
            else icon(c,c.state.active_tab,ImVec2(a.x+(w-85)/2,a.y+39),85,IM_COL32(85,87,103,200));
            label(c,ImVec2(a.x+12,a.y+76),"Imagem indisponivel",muted,true);
        }
        const bool favorite = c.state.favorites.count(x.id) != 0;
        star(dl, ImVec2(b.x-15,a.y+15), 7, favorite?accent:muted, favorite);
        dl->PushClipRect(ImVec2(a.x+10,a.y+107),ImVec2(b.x-10,b.y-4),true);
        dl->AddText(c.font_small,c.font_small->FontSize,ImVec2(a.x+11,a.y+109),
            IM_COL32(202,209,214,255),x.name.c_str(),nullptr,w-18);
        dl->PopClipRect();
        if(ImGui::IsItemHovered()) {
            ImGui::BeginTooltip(); ImGui::TextUnformatted(x.name.c_str());
            ImGui::Text("ID: %llu",static_cast<unsigned long long>(x.id)); ImGui::EndTooltip();
        }
        if(hit) {
            const auto mouse = ImGui::GetIO().MousePos;
            if(mouse.x>b.x-27 && mouse.y<a.y+27) {
                if(favorite) c.state.favorites.erase(x.id); else c.state.favorites.insert(x.id);
            } else {
                c.state.sel_card=int(i); c.state.selected_item_id=x.id;c.state.selected_card_key=key;
                c.state.selected_label=x.name;
                c.state.status="Selecionado: "+x.name;
#ifndef SKINCHANGER_CATALOG_VIEWER
                if(c.bridge.artifact(x.id))c.bridge.choose_style(x.id,x.level>0?x.level:1,x.variant>=0?x.variant:0);
                c.bridge.remember(x.id);
                if(c.state.auto_apply) {
                    const auto gate=application_gate(c.bridge.ready(),c.bridge.busy(),
                        c.state.game_pid!=0,c.bridge.supported(x.id));
                    if(gate==ApplyGate::Ready)c.bridge.apply(x.id);
                    else c.state.status=application_gate_message(gate);
                }
#endif
            }
        }
        ImGui::PopID();
    }
    if(!shown) {
        ImGui::TextDisabled("Nenhum resultado para os filtros atuais.");
        if(c.state.favorites_only) ImGui::TextDisabled("Filtro Favoritos ativo.");
        if(c.state.novidades_only) ImGui::TextDisabled("Filtro Novidades ativo.");
    }
}
bool row(Context& c,int key,const std::string& name,const std::string& sub,int image,bool selected) {
    ImGui::PushID(key); ImVec2 a=ImGui::GetCursorScreenPos(),b(a.x+ImGui::GetContentRegionAvail().x,a.y+59);
    bool hit=ImGui::InvisibleButton("row",ImVec2(b.x-a.x,59)); auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(a,b,selected?IM_COL32(58,25,34,255):IM_COL32(23,23,31,255),4);
    if(selected) dl->AddRectFilled(a,ImVec2(a.x+2,b.y),accent);
    if(!photo(c,image,ImVec2(a.x+7,a.y+6),ImVec2(a.x+80,b.y-6))) {
        if(c.state.active_tab==6)melee_placeholder(name,ImVec2(a.x+6,a.y+8),ImVec2(a.x+80,b.y-8),muted);
        else icon(c,c.state.active_tab,ImVec2(a.x+6,a.y+17),72,muted);
    }
    dl->PushClipRect(ImVec2(a.x+90,a.y),ImVec2(b.x-6,b.y),true);
    label(c,ImVec2(a.x+90,a.y+10),name,IM_COL32(222,229,233,255));
    label(c,ImVec2(a.x+90,a.y+35),sub,selected?accent:muted,true);
    if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ImGui::TextUnformatted(name.c_str());ImGui::TextUnformatted(sub.c_str());ImGui::EndTooltip();}
    dl->PopClipRect(); ImGui::PopID(); return hit;
}
#ifndef SKINCHANGER_CATALOG_VIEWER
void artifact_controls(Context& c,const WeaponEntry& entry) {
    const auto row=std::find_if(entry.skins.begin(),entry.skins.end(),[&](const auto& s){return c.bridge.artifact(s.item_id);});
    if(row==entry.skins.end())return;
    const auto item=row->item_id;
    auto selected=c.bridge.choice(item);
    const auto& styles=c.bridge.styles(item);
    std::string title="Nivel "+std::to_string(selected.level);
    for(const auto& s:styles)if(s.level==selected.level&&s.variant==selected.variant)title+=" - "+s.label;
    ImGui::BeginDisabled(c.bridge.busy());
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##artifactstyle",title.c_str())){
        for(const auto& s:styles){
            const auto label="Nivel "+std::to_string(s.level)+" - "+s.label;
            if(ImGui::Selectable(label.c_str(),s.level==selected.level&&s.variant==selected.variant)){
                c.bridge.choose_style(item,s.level,s.variant);c.bridge.remember(item);c.state.selected_item_id=item;
            }
        }
        ImGui::EndCombo();
    }
    selected=c.bridge.choice(item);
    const auto colors=c.bridge.colors(item);
    std::string color_label="Escolha a cor";
    for(const auto& color:colors)if(color.id==selected.color||(selected.level==1&&color.id==0))color_label=color.name;
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##artifactcolor",color_label.c_str())){
        for(const auto& color:colors)if(ImGui::Selectable(color.name.c_str(),color.id==selected.color)){
            c.bridge.choose_color(item,color.id);c.bridge.remember(item);c.state.selected_item_id=item;
            if(c.state.auto_apply)c.bridge.apply(item);
        }
        if(colors.empty())ImGui::TextDisabled("Atualize as cores disponiveis no jogo.");
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(!c.bridge.ready()||!c.state.game_pid);
    if(ImGui::Button("Atualizar cores do jogo"))c.bridge.refresh_colors();
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::TextDisabled("Artefatos: aplicar no treino ou em partida.");
    if(!entry.model_photos.empty())ImGui::Checkbox("Ver fotos da familia extraidas do EXE",&c.state.artifact_gallery);
}
#endif
void artifact_gallery(Context& c,const WeaponEntry& entry) {
    ImGui::TextDisabled("Fotos de modelo; nao identificam cor ou nivel.");
    const float w=(ImGui::GetContentRegionAvail().x-8)/2;
    for(size_t i=0;i<entry.model_photos.size();++i){
        if(i%2)ImGui::SameLine(0,8);
        const auto a=ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(w,132));
        ImGui::GetWindowDrawList()->AddRectFilled(a,ImVec2(a.x+w,a.y+132),IM_COL32(23,23,31,255),7);
        photo(c,entry.model_photos[i].image_index,ImVec2(a.x+8,a.y+8),ImVec2(a.x+w-8,a.y+106));
        label(c,ImVec2(a.x+10,a.y+111),"Modelo "+std::to_string(entry.model_photos[i].model_id),muted,true);
    }
}
void search_field(const char* id, const char* hint, char* value, size_t capacity) {
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(std::max(40.f, ImGui::GetContentRegionAvail().x - 32.f));
    ImGui::InputTextWithHint("##search", hint, value, capacity);
    ImGui::SameLine(0, 4);
    if (ImGui::Button("x##clear", ImVec2(26, 0))) value[0] = 0;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Limpar busca");
    ImGui::PopID();
}
void weapons(Context& c,bool details) {
    auto& st=c.state; auto pool=c.catalog.by_category[st.active_tab];
    if(st.novidades_only) pool.erase(std::remove_if(pool.begin(),pool.end(),[&](int index){
        const auto& skins=c.catalog.entries[index].skins;
        return std::none_of(skins.begin(),skins.end(),[](const SkinItem& skin){return skin.is_new;});
    }),pool.end());
    if(std::find(pool.begin(),pool.end(),st.sel_entry[st.active_tab])==pool.end()) {
        st.sel_entry[st.active_tab]=pool.empty()?-1:pool.front();
        st.selected_item_id=0;st.selected_card_key.clear();st.sel_card=-1;
    }
    if(!details) {
        ImGui::TextColored(theme::kColAccent, "%s", st.active_tab==5?"CEU":st.active_tab==6?"FACAS E BRANCAS":"ARMAS");
        ImGui::TextDisabled("%u nesta categoria",unsigned(pool.size()));
        search_field("models",st.active_tab==6?"Buscar modelo":"Buscar arma",st.weapon_filter,sizeof(st.weapon_filter));
        ImGui::BeginChild("list",ImVec2(0,0),false);
        for(int idx:pool) {
            auto& e=c.catalog.entries[idx]; if(!matches(e.name,st.weapon_filter)) continue;
            auto p=std::find_if(e.skins.begin(),e.skins.end(),[](const SkinItem& s){return s.image_index>=0;});
            if(row(c,idx,e.name,p==e.skins.end()?std::to_string(e.skins.size())+" skins":p->name,
                p==e.skins.end()?-1:p->image_index,st.sel_entry[st.active_tab]==idx)) {
                st.sel_entry[st.active_tab]=idx; st.sel_card=-1; st.skin_filter[0]=0;st.selected_item_id=0;st.selected_card_key.clear();st.artifact_gallery=false;
#ifndef SKINCHANGER_CATALOG_VIEWER
                const auto artifact=std::find_if(e.skins.begin(),e.skins.end(),[&](const auto& s){return c.bridge.artifact(s.item_id);});
                if(artifact!=e.skins.end()){
                    c.bridge.choose_style(artifact->item_id,1,0);c.bridge.remember(artifact->item_id);st.selected_item_id=artifact->item_id;
                }
#endif
            }
        }
        ImGui::EndChild(); return;
    }
    int idx=st.sel_entry[st.active_tab]; if(idx<0||idx>=int(c.catalog.entries.size())) return;
    auto& e=c.catalog.entries[idx];
    ImGui::TextUnformatted(e.name.c_str()); ImGui::TextDisabled("%u skins disponiveis",unsigned(e.skins.size()));
    if(st.active_tab!=5&&st.active_tab!=6&&(!e.camos.empty()||!c.catalog.universal_camos.empty())) {
        if(ImGui::RadioButton("Skins",!st.show_camos)){st.show_camos=false;st.sel_card=-1;st.selected_item_id=0;st.selected_card_key.clear();}
        ImGui::SameLine(); if(ImGui::RadioButton("Camuflagens",st.show_camos)){st.show_camos=true;st.sel_card=-1;st.selected_item_id=0;st.selected_card_key.clear();}
    }
    search_field("skins","Buscar skin ou ID",st.skin_filter,sizeof(st.skin_filter));
#ifdef SKINCHANGER_CATALOG_VIEWER
    if(!e.model_photos.empty())ImGui::Checkbox("Ver fotos da familia",&st.artifact_gallery);
#else
    artifact_controls(c,e);
#endif
    std::vector<Card> items;
    if(st.show_camos&&st.active_tab!=5&&st.active_tab!=6) {
        for(auto& s:e.camos) items.push_back({s.name,s.item_id,s.image_index,false,"texture"});
        for(auto& s:c.catalog.universal_camos) items.push_back({s.name,s.item_id,s.image_index,false,"texture"});
    } else for(auto& s:e.skins) {
        std::string name = s.name;
        if (!s.variant.empty()) name += " - " + s.variant;
        else if (s.level > 0) name += " - Lv " + std::to_string(s.level);
        items.push_back({name,s.item_id,s.image_index,false,s.preview_kind,s.level,s.variant_set,s.is_new});
    }
    ImGui::BeginChild("cards",ImVec2(0,0),false);
    if(st.artifact_gallery&&!e.model_photos.empty())artifact_gallery(c,e);else cards(c,items);
    ImGui::EndChild();
}
void heroes(Context& c,bool details) {
    auto& st=c.state; std::map<int,std::vector<const Character*>> groups;
    for(auto& x:c.catalog.characters) if(x.hero>0&&(!st.novidades_only||x.is_new)) groups[x.hero].push_back(&x);
    if(!groups.count(st.selected_hero)) {
        st.selected_hero=groups.empty()?-1:(groups.count(101)?101:groups.begin()->first);
        st.selected_item_id=0;st.selected_card_key.clear();st.sel_card=-1;
    }
    if(!details) {
        ImGui::TextColored(theme::kColAccent,"PERSONAGENS");
        ImGui::TextDisabled("%u nesta categoria",unsigned(groups.size()));
        search_field("heroes","Buscar personagem",st.weapon_filter,sizeof(st.weapon_filter));
        ImGui::BeginChild("herolist",ImVec2(0,0),false);
        for(auto& pair:groups) {
            const auto base=std::find_if(pair.second.begin(),pair.second.end(),
                [](const Character* x){return x->hero_skin<0;});
            std::string name=(base==pair.second.end()?pair.second.front():*base)->name;
            auto dash=name.find(" - "); if(dash!=std::string::npos) name.resize(dash);
            if(!matches(name,st.weapon_filter)) continue;
            if(row(c,pair.first,name,std::to_string(pair.second.size())+" variantes",
                pair.second.front()->base_portrait_index,st.selected_hero==pair.first)) {
                st.selected_hero=pair.first;st.sel_card=-1;st.skin_filter[0]=0;st.selected_item_id=0;st.selected_card_key.clear();
            }
        }
        ImGui::EndChild();
    } else {
        auto& skins=groups[st.selected_hero];
        std::string name=skins.empty()?"HEROI":skins.front()->name;
        for(auto* x:skins) if(x->hero_skin<0){name=x->name;break;}
        auto dash=name.find(" - "); if(dash!=std::string::npos) name.resize(dash);
        ImGui::TextUnformatted(name.c_str());
        search_field("hero_skins","Buscar skin / ID",st.skin_filter,sizeof(st.skin_filter));
        ImGui::TextDisabled("%u skins disponiveis",unsigned(skins.size()));
#ifndef SKINCHANGER_CATALOG_VIEWER
        ImGui::TextDisabled("Visual livre: pode usar outro heroi equipado.");
#endif
        std::vector<Card> items;
        for(auto* x:skins) {
            std::string title=x->name;
            if(!x->variant.empty())title+=" - "+x->variant;
            else if(x->level>0)title+=" - Lv "+std::to_string(x->level);
            items.push_back({title,x->item_id,x->base_portrait_index,true,"",x->level,-1,x->is_new});
        }
        ImGui::BeginChild("herocards",ImVec2(0,0),false); cards(c,items); ImGui::EndChild();
    }
}
#ifndef SKINCHANGER_CATALOG_VIEWER
config::Config capture_config(const Context& c) {
    config::Config cfg;
    cfg.menu={c.state.auto_apply,c.state.opaque_background,c.state.novidades_only,
        c.state.favorites_only,c.state.active_tab};
    cfg.selection=c.bridge.selection();
    return cfg;
}
size_t apply_config(Context& c,const config::Config& cfg) {
    auto& st=c.state;
    st.auto_apply=cfg.menu.auto_apply;st.opaque_background=cfg.menu.opaque_background;
    st.novidades_only=cfg.menu.novidades_only;st.favorites_only=cfg.menu.favorites_only;
    if(st.active_tab!=cfg.menu.active_tab) {
        st.active_tab=cfg.menu.active_tab;st.weapon_filter[0]=st.skin_filter[0]=0;
        st.show_camos=false;st.artifact_gallery=false;
    }
    st.sel_card=-1;st.selected_item_id=0;st.selected_card_key.clear();
    return c.bridge.restore_selection(cfg.selection);
}
float row_width(int buttons) {
    return (ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x*(buttons-1))/buttons;
}
void configs_panel(Context& c) {
    auto& st=c.state;
    if(st.config_list_stale){st.config_names=config::list(c.root_dir);st.config_list_stale=false;}
    const std::string name=st.config_name;
    const bool exists=std::find(st.config_names.begin(),st.config_names.end(),name)!=st.config_names.end();
    bool load_now=false;
    if(ImGui::BeginListBox("##configs",ImVec2(-1,ImGui::GetTextLineHeightWithSpacing()*5+10))) {
        for(const auto& n:st.config_names) {
            if(ImGui::Selectable(n.c_str(),n==name,ImGuiSelectableFlags_AllowDoubleClick)) {
                strncpy_s(st.config_name,n.c_str(),_TRUNCATE);
                load_now=ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            }
        }
        if(st.config_names.empty())ImGui::TextDisabled("Nenhuma config salva ainda.");
        ImGui::EndListBox();
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##configname","Nome da config",st.config_name,sizeof(st.config_name));
    const float w=row_width(3);
    if(ImGui::Button(exists?"Sobrescrever":"Salvar",ImVec2(w,0))) {
        std::string error;
        if(!config::valid_name(name)||name==config::kAutosaveName)
            st.config_message="Nome invalido: use letras, numeros, espaco, - ou _ (ate 32).";
        else {
            const auto cfg=capture_config(c);
            if(config::write(config::path_for(c.root_dir,name),cfg,error))
                st.config_message="Config \""+name+"\" salva com "+std::to_string(cfg.selection.items.size())+" skin(s).";
            else st.config_message="Falha ao salvar: "+error+".";
            st.config_list_stale=true;
        }
    }
    ImGui::SameLine();ImGui::BeginDisabled(!exists);
    if(ImGui::Button("Carregar",ImVec2(w,0)))load_now=true;
    ImGui::SameLine();
    if(ImGui::Button("Excluir",ImVec2(w,0)))ImGui::OpenPopup("Excluir config");
    ImGui::EndDisabled();
    if(load_now) {
        const std::string target=st.config_name;
        config::Config cfg;std::string error;
        if(config::read(config::path_for(c.root_dir,target),kCategoryCount,cfg,error)) {
            const auto accepted=apply_config(c,cfg);
            st.config_message="Config \""+target+"\" carregada: "+std::to_string(accepted)+" skin(s)";
            if(accepted<cfg.selection.items.size())
                st.config_message+=", "+std::to_string(cfg.selection.items.size()-accepted)+" sem vinculo no catalogo atual";
            st.config_message+=". Use Aplicar todas para aplicar no jogo.";
        } else st.config_message="Falha ao carregar: "+error+".";
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,ImVec2(.5f,.5f));
    if(ImGui::BeginPopupModal("Excluir config",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Excluir \"%s\"? Isso nao pode ser desfeito.",st.config_name);
        ImGui::Dummy(ImVec2(0,4));
        if(ImGui::Button("Excluir",ImVec2(120,0))) {
            std::string error;const std::string target=st.config_name;
            st.config_message=config::remove(c.root_dir,target,error)
                ?"Config \""+target+"\" excluida.":"Falha ao excluir: "+error+".";
            st.config_name[0]=0;st.config_list_stale=true;ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Cancelar",ImVec2(120,0)))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(!st.config_message.empty()){ImGui::PushFont(c.font_small);ImGui::TextWrapped("%s",st.config_message.c_str());ImGui::PopFont();}
}
#endif
} // namespace
void apply_style() {
    auto& s=ImGui::GetStyle(); s.WindowPadding=ImVec2(0,0);s.FramePadding=ImVec2(8,4);s.ItemSpacing=ImVec2(8,5);
    s.WindowRounding=10;s.ChildRounding=7;s.FrameRounding=7;s.ScrollbarSize=7;s.WindowBorderSize=s.ChildBorderSize=0;
    s.PopupRounding=8;s.PopupBorderSize=1;s.GrabRounding=7;s.WindowTitleAlign=ImVec2(.5f,.5f);
    s.SeparatorTextBorderSize=1;s.SeparatorTextPadding=ImVec2(0,4);
    s.Colors[ImGuiCol_Text]=ImVec4(.86f,.89f,.91f,1);s.Colors[ImGuiCol_TextDisabled]=ImVec4(.47f,.53f,.58f,1);
    s.Colors[ImGuiCol_WindowBg]=ImVec4(.035f,.035f,.05f,.98f);s.Colors[ImGuiCol_ChildBg]=ImVec4(.035f,.035f,.05f,.4f);
    s.Colors[ImGuiCol_PopupBg]=ImVec4(.045f,.045f,.06f,.98f);
    s.Colors[ImGuiCol_Border]=ImVec4(1,0,0,.25f);
    s.Colors[ImGuiCol_FrameBg]=ImVec4(.065f,.065f,.085f,1);
    s.Colors[ImGuiCol_FrameBgHovered]=ImVec4(.11f,.07f,.09f,1);
    s.Colors[ImGuiCol_FrameBgActive]=ImVec4(.16f,.07f,.1f,1);
    s.Colors[ImGuiCol_TitleBg]=ImVec4(.06f,.03f,.045f,1);
    s.Colors[ImGuiCol_TitleBgActive]=ImVec4(.16f,.035f,.06f,1);
    s.Colors[ImGuiCol_TitleBgCollapsed]=ImVec4(.06f,.03f,.045f,1);
    s.Colors[ImGuiCol_CheckMark]=theme::kColAccent;
    s.Colors[ImGuiCol_Button]=ImVec4(.22f,.09f,.115f,1);
    s.Colors[ImGuiCol_ButtonHovered]=ImVec4(.48f,.04f,.08f,1);
    s.Colors[ImGuiCol_ButtonActive]=theme::kColAccent;
    s.Colors[ImGuiCol_Header]=ImVec4(1,0,0,.2f);
    s.Colors[ImGuiCol_HeaderHovered]=ImVec4(1,0,0,.3f);
    s.Colors[ImGuiCol_HeaderActive]=ImVec4(1,0,0,.45f);
    s.Colors[ImGuiCol_Separator]=ImVec4(1,0,0,.3f);
    s.Colors[ImGuiCol_ScrollbarBg]=ImVec4(0,0,0,0);
    s.Colors[ImGuiCol_ScrollbarGrab]=ImVec4(.3f,.1f,.14f,1);
    s.Colors[ImGuiCol_ScrollbarGrabHovered]=ImVec4(.48f,.04f,.08f,1);
    s.Colors[ImGuiCol_ScrollbarGrabActive]=theme::kColAccent;
    s.Colors[ImGuiCol_ModalWindowDimBg]=ImVec4(0,0,0,.55f);
    s.Colors[ImGuiCol_NavHighlight]=ImVec4(1,0,0,.6f);
}
#ifndef SKINCHANGER_CATALOG_VIEWER
void poll_game(Context& c) { detect_game(c); }
#endif
bool init_fonts(Context& c,const std::string& dir) {
    auto& io=ImGui::GetIO();
    ImFontGlyphRangesBuilder builder;
    for(const auto& e:c.catalog.entries){builder.AddText(e.name.c_str());for(const auto& s:e.skins)builder.AddText(s.name.c_str());}
    for(const auto& h:c.catalog.characters)builder.AddText(h.name.c_str());
    static ImVector<ImWchar> ranges;builder.BuildRanges(&ranges);
    auto load=[&](const char* file,float size) {
        ImFontConfig cfg;cfg.OversampleH=3;cfg.OversampleV=2;
#ifdef SKINCHANGER_CATALOG_VIEWER
        const auto bytes = viewer::resource(std::string_view(file) == "/Nunito-Bold.ttf"
            ? RES_FONT_BOLD : RES_FONT_SEMIBOLD);
        cfg.FontDataOwnedByAtlas = false;
        ImFont* font = bytes.empty() ? nullptr : io.Fonts->AddFontFromMemoryTTF(
            const_cast<char*>(bytes.data()), static_cast<int>(bytes.size()), size, &cfg);
#else
        ImFont* font=io.Fonts->AddFontFromFileTTF((dir+file).c_str(),size,&cfg);
#endif
        if(font && GetFileAttributesW(L"C:\\Windows\\Fonts\\msyh.ttc")!=INVALID_FILE_ATTRIBUTES){
            ImFontConfig merge;merge.MergeMode=true;merge.OversampleH=1;merge.OversampleV=1;
            io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msyh.ttc",size,&merge,ranges.Data);
        }
        return font;
    };
    c.font_regular=load("/Nunito-SemiBold.ttf",14);
    c.font_medium=load("/Nunito-Bold.ttf",14);
    c.font_semibold=load("/Nunito-Bold.ttf",17);
    c.font_small=load("/Nunito-SemiBold.ttf",12);
    if(!c.font_regular)c.font_regular=io.Fonts->AddFontDefault();
    if(!c.font_medium)c.font_medium=c.font_regular;if(!c.font_semibold)c.font_semibold=c.font_regular;if(!c.font_small)c.font_small=c.font_regular;
#ifndef SKINCHANGER_CATALOG_VIEWER
    auto login_font=[&](const char* file,float size){
        ImFontConfig cfg;cfg.OversampleH=3;cfg.OversampleV=2;cfg.PixelSnapH=true;
        const std::string path=dir+file;
        return GetFileAttributesA(path.c_str())==INVALID_FILE_ATTRIBUTES?nullptr:
            io.Fonts->AddFontFromFileTTF(path.c_str(),size,&cfg);
    };
    c.font_login_title=login_font("/poppins_semibold.ttf",24);
    c.font_login=login_font("/poppins_medium.ttf",15);
    c.font_login_small=login_font("/poppins_regular.ttf",12.5f);
#endif
    if(!c.font_login_title)c.font_login_title=c.font_semibold;
    if(!c.font_login)c.font_login=c.font_medium;
    if(!c.font_login_small)c.font_login_small=c.font_small;
    io.FontDefault=c.font_regular;return io.Fonts->Build();
}
bool init_textures(Context& c,const std::string& dir) {
#ifdef SKINCHANGER_CATALOG_VIEWER
    c.textures.init(c.device);
    c.catalog_images.init(c.device);
    const auto catalog = viewer::resource(RES_IMAGES);
    c.catalog_images.index_png_blob(catalog.data(), catalog.size());
    const auto logo = viewer::resource(RES_LOGO);
    c.logo = c.textures.load_memory(logo.data(), logo.size());
    if (!c.logo) {
        const auto fallback = viewer::resource(RES_LOGO_FALLBACK);
        c.logo = c.textures.load_memory(fallback.data(), fallback.size());
    }
    constexpr int ids[kCategoryCount] = {
        RES_TAB_RIFLE, RES_TAB_SMG, RES_TAB_SNIPER, RES_TAB_SHOTGUN,
        RES_TAB_PISTOL, 0, RES_TAB_MELEE, 0
    };
    for (int i = 0; i < kCategoryCount; ++i) {
        if (!ids[i]) continue;
        const auto icon = viewer::resource(ids[i]);
        if (icon.size() < 24) continue;
        c.tab_icon[i] = c.textures.load_memory(icon.data(), icon.size());
        if (!c.tab_icon[i]) continue;
        const auto* png = reinterpret_cast<const unsigned char*>(icon.data());
        c.tab_icon_w[i] = float((unsigned(png[16]) << 24) | (unsigned(png[17]) << 16) |
                                 (unsigned(png[18]) << 8) | png[19]);
        c.tab_icon_h[i] = float((unsigned(png[20]) << 24) | (unsigned(png[21]) << 16) |
                                 (unsigned(png[22]) << 8) | png[23]);
    }
#else
    c.textures.init(c.device);c.catalog_images.init(c.device);c.catalog_images.index_png_blob(dir+"/catalog.bin");
    c.logo=c.textures.load_file(dir+"/ultra_logo.png");
    if(!c.logo)c.logo=c.textures.load_file(dir+"/logo_skull.png");
    const char* names[]={"tab_rifle.png","tab_smg.png","tab_sniper.png","tab_shotgun.png","tab_pistol.png","","tab_melee.png",""};
    for(int i=0;i<kCategoryCount;++i) {
        if(!*names[i])continue;auto path=dir+"/"+names[i];c.tab_icon[i]=c.textures.load_file(path);
        std::ifstream f(path,std::ios::binary);unsigned char b[24]={};
        if(f.read(reinterpret_cast<char*>(b),24)) {
            c.tab_icon_w[i]=float((unsigned(b[16])<<24)|(unsigned(b[17])<<16)|(unsigned(b[18])<<8)|b[19]);
            c.tab_icon_h[i]=float((unsigned(b[20])<<24)|(unsigned(b[21])<<16)|(unsigned(b[22])<<8)|b[23]);
        }
    }
#endif
    c.state.status="Catalogo visual local";return c.catalog_images.blob_count()>0;
}
void render(Context& c,float) {
    auto& st=c.state;if(!st.open)return;
#ifndef SKINCHANGER_CATALOG_VIEWER
    detect_game(c);
#endif
    ImGui::SetNextWindowPos(ImVec2(0,0),ImGuiCond_Always);ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize,ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(st.opaque_background?.98f:.84f);
    ImGui::Begin("##skinchanger",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize);
    auto win=ImGui::GetWindowPos(),size=ImGui::GetWindowSize();auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(win,ImVec2(win.x+size.x,win.y+62),IM_COL32(10,10,15,255),9);
    if(c.logo)dl->AddImage(reinterpret_cast<ImTextureID>(c.logo),ImVec2(win.x+18,win.y+8),ImVec2(win.x+64,win.y+49));
    dl->AddText(c.font_semibold,c.font_semibold->FontSize,ImVec2(win.x+76,win.y+11),IM_COL32(241,241,247,255),"ULTRA");
    label(c,ImVec2(win.x+76,win.y+34),"SKIN COLLECTION",muted,true);
#ifndef SKINCHANGER_CATALOG_VIEWER
    const bool game_open = st.game_pid != 0;
    const bool bridge_ready = c.bridge.ready() && !c.bridge.busy();
    const char* connection = !game_open ? "Jogo fechado" : !c.bridge.ready() ? "Ponte indisponivel" : c.bridge.busy() ? "Processando" : "Jogo aberto / ponte local";
    const ImU32 connection_color = game_open && bridge_ready ? IM_COL32(113,215,153,255) : IM_COL32(235,180,105,255);
    dl->AddCircleFilled(ImVec2(win.x+193,win.y+39),3.5f,connection_color);
    label(c,ImVec2(win.x+202,win.y+34),connection,connection_color,true);
#endif
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(0,0,0,0));
    ImGui::SetCursorPos(ImVec2(size.x-356,17));if(ImGui::Button("Configs",ImVec2(72,28)))st.settings_open=!st.settings_open;
    ImGui::SetCursorPos(ImVec2(size.x-252,17));
    ImGui::PushStyleColor(ImGuiCol_Text,theme::kColAccent);
    if(ImGui::Button(st.favorites_only?"Favoritos *":"Favoritos",ImVec2(96,28)))st.favorites_only=!st.favorites_only;
    if(ImGui::IsItemHovered())ImGui::SetTooltip(st.favorites_only?"Mostrar todas as skins":"Mostrar somente favoritos");
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(ImVec2(size.x-105,18));
    ImVec2 sun=ImGui::GetCursorScreenPos();
    if(ImGui::InvisibleButton("appearance",ImVec2(24,24)))st.opaque_background=!st.opaque_background;
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Alternar fundo opaco");
    ImVec2 center(sun.x+12,sun.y+12);dl->AddCircle(center,4,muted,16,1);
    for(int i=0;i<8;++i){float a=i*.78539816f;dl->AddLine(ImVec2(center.x+std::cos(a)*7,center.y+std::sin(a)*7),ImVec2(center.x+std::cos(a)*9,center.y+std::sin(a)*9),muted);}
    ImGui::SetCursorPos(ImVec2(size.x-69,17));if(ImGui::Button("_",ImVec2(28,28)))st.minimize_requested=true;
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Minimizar");
    ImGui::SetCursorPos(ImVec2(size.x-35,17));
#ifndef SKINCHANGER_CATALOG_VIEWER
    ImGui::BeginDisabled(c.bridge.busy());
#endif
    if(ImGui::Button("x",ImVec2(28,28)))st.unload_requested=true;
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("Fechar aplicativo");
#ifndef SKINCHANGER_CATALOG_VIEWER
    ImGui::EndDisabled();
#endif
    ImGui::PopStyleColor();
    float top=72,bottom=size.y-128,left=208;
    dl->AddRectFilledMultiColor(ImVec2(win.x+240,win.y+top),ImVec2(win.x+size.x-12,win.y+top+110),
        IM_COL32(255,0,0,20),IM_COL32(255,0,0,0),IM_COL32(255,0,0,0),IM_COL32(255,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(6,6));
    ImGui::SetCursorPos(ImVec2(14,top));ImGui::BeginChild("left",ImVec2(left,bottom-top),false);
    if(st.active_tab==7)heroes(c,false);else weapons(c,false);ImGui::EndChild();
    ImGui::SetCursorPos(ImVec2(240,top));ImGui::BeginChild("right",ImVec2(size.x-254,bottom-top),false);
    if(st.active_tab==7)heroes(c,true);else weapons(c,true);ImGui::EndChild();ImGui::PopStyleVar();
    dl->AddLine(ImVec2(win.x+14,win.y+bottom+4),ImVec2(win.x+size.x-14,win.y+bottom+4),IM_COL32(255,0,0,65));
    ImGui::SetCursorPos(ImVec2(14,size.y-119));tabs(c);
#ifdef SKINCHANGER_CATALOG_VIEWER
    ImGui::SetCursorPos(ImVec2(18,size.y-57));
    ImGui::BeginDisabled();
    ImGui::Checkbox("Auto aplicar",&st.auto_apply);
    ImGui::SetCursorPos(ImVec2(size.x-343,size.y-62));
    ImGui::Button("Aplicar todas",ImVec2(154,36));
    ImGui::SameLine(0,10);
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(1,0,0,1));
    ImGui::Button("Aplicar skin",ImVec2(164,36));
    ImGui::PopStyleColor();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Disponivel apenas na interface de aplicacao. Aqui voce pode navegar pelo catalogo.");
    ImGui::EndDisabled();
    ImGui::SetCursorPos(ImVec2(18,size.y-18));
    ImGui::PushFont(c.font_small);
    ImGui::TextDisabled("%s",st.status.c_str());
    ImGui::PopFont();
#else
    const auto apply_gate=application_gate(c.bridge.ready(),c.bridge.busy(),st.game_pid!=0);
    const auto single_gate=application_gate(c.bridge.ready(),c.bridge.busy(),st.game_pid!=0,
        c.bridge.supported(st.selected_item_id));
    const auto gate_hint=[&](ApplyGate gate) {
        if(gate!=ApplyGate::Ready && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::BeginTooltip();
            if(gate==ApplyGate::BridgeUnavailable)ImGui::TextWrapped("%s",c.bridge.status().c_str());
            else ImGui::TextUnformatted(application_gate_message(gate));
            ImGui::EndTooltip();
        }
    };
    ImGui::SetCursorPos(ImVec2(18,size.y-57));
    ImGui::BeginDisabled(apply_gate!=ApplyGate::Ready);
    ImGui::Checkbox("Auto aplicar",&st.auto_apply);gate_hint(apply_gate);ImGui::EndDisabled();
    const size_t selected_count = c.bridge.selection().items.size();
    ImGui::SetCursorPos(ImVec2(size.x-343,size.y-62));
    ImGui::BeginDisabled(apply_gate!=ApplyGate::Ready || selected_count==0);
    const std::string apply_all_label="Aplicar todas ("+std::to_string(selected_count)+")";
    if(ImGui::Button(apply_all_label.c_str(),ImVec2(154,36)))c.bridge.apply_all();
    if(selected_count==0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Selecione skins antes de aplicar.");
    else gate_hint(apply_gate);
    ImGui::EndDisabled();ImGui::SameLine(0,10);
    ImGui::BeginDisabled(single_gate!=ApplyGate::Ready);
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(1,0,0,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(1,.16f,.16f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(.78f,0,0,1));
    if(ImGui::Button(c.bridge.busy()?"Processando...":"Aplicar skin",ImVec2(164,36)))c.bridge.apply(st.selected_item_id);
    gate_hint(single_gate);
    ImGui::PopStyleColor(3);
    ImGui::EndDisabled();
    ImGui::SetCursorPos(ImVec2(18,size.y-37));
    ImGui::PushFont(c.font_small);
    std::string selection = "Nenhuma skin selecionada";
    if(st.selected_item_id) {
        selection = "ID " + std::to_string(st.selected_item_id);
        for(const auto& entry : c.catalog.entries) {
            for(const auto& skin : entry.skins) if(skin.item_id==st.selected_item_id) { selection=entry.name+" - "+skin.name; break; }
            for(const auto& camo : entry.camos) if(camo.item_id==st.selected_item_id) { selection=entry.name+" - "+camo.name; break; }
        }
        for(const auto& hero : c.catalog.characters) if(hero.item_id==st.selected_item_id) { selection=hero.name; break; }
        for(const auto& camo : c.catalog.universal_camos) if(camo.item_id==st.selected_item_id) { selection=camo.name; break; }
    }
    ImGui::PushClipRect(ImGui::GetCursorScreenPos(),ImVec2(win.x+size.x-350,win.y+size.y-20),true);
    ImGui::TextUnformatted(selection.c_str());
    ImGui::PopClipRect();
    if(ImGui::IsItemHovered() && st.selected_item_id) ImGui::SetTooltip("%s",selection.c_str());
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(18,size.y-18));ImGui::PushFont(c.font_small);
    const char* footer=apply_gate==ApplyGate::GameClosed || apply_gate==ApplyGate::Busy
        ? application_gate_message(apply_gate):c.bridge.status().c_str();
    ImGui::PushClipRect(ImGui::GetCursorScreenPos(),ImVec2(win.x+size.x-12,win.y+size.y),true);
    ImGui::TextUnformatted(footer);
    ImGui::PopClipRect();
    if(ImGui::IsItemHovered()){ImGui::BeginTooltip();ImGui::TextWrapped("%s",c.bridge.status().c_str());
        ImGui::TextUnformatted(st.status.c_str());ImGui::EndTooltip();}
    ImGui::PopFont();
#endif
    if(st.settings_open) {
        ImGui::SetNextWindowSize(ImVec2(420,0),ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,ImVec2(.5f,.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(16,14));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8,7));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(10,6));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1);
        if(ImGui::Begin("Configuracoes",&st.settings_open,
                ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings)) {
#ifndef SKINCHANGER_CATALOG_VIEWER
            ImGui::SeparatorText("JOGO");
            const bool running=st.game_pid!=0;
            const ImVec2 dot=ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dot.x+5,dot.y+ImGui::GetTextLineHeight()/2),4,
                running?IM_COL32(60,200,90,255):IM_COL32(120,120,130,255));
            ImGui::Dummy(ImVec2(10,0));ImGui::SameLine();
            if(running)ImGui::Text("BloodStrike aberto (PID %lu)",st.game_pid);
            else ImGui::TextDisabled("BloodStrike fechado");
            ImGui::PushFont(c.font_small);
            ImGui::TextDisabled("%s",c.bridge.status().c_str());
            if(ImGui::IsItemHovered()&&!c.bridge.report().empty()){
                ImGui::BeginTooltip();ImGui::TextUnformatted(c.bridge.report().c_str());ImGui::EndTooltip();
            }
            ImGui::PopFont();
            if(!IsUserAnAdmin()) {
                ImGui::TextColored(ImVec4(1,.55f,.3f,1),"Sem permissao de administrador.");
                ImGui::SameLine();ImGui::BeginDisabled(c.bridge.busy());
                if(ImGui::SmallButton("Reabrir como admin"))st.elevate_requested=true;
                ImGui::EndDisabled();
            }
            ImGui::BeginDisabled(!c.bridge.ready()||c.bridge.busy());
            const float w3=row_width(3);
            if(ImGui::Button("Verificar",ImVec2(w3,0)))c.bridge.probe();
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("Testa a conexao com o jogo sem aplicar nada.");
            ImGui::SameLine();
            if(ImGui::Button("Restaurar",ImVec2(w3,0)))c.bridge.restore();
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("Remove os visuais aplicados.");
            ImGui::SameLine();ImGui::BeginDisabled(!running);
            if(ImGui::Button("Atualizar catalogo",ImVec2(w3,0)))c.bridge.update_catalog();
            ImGui::EndDisabled();
            ImGui::EndDisabled();

            ImGui::Dummy(ImVec2(0,2));
            ImGui::SeparatorText("CONFIGS");
            configs_panel(c);
            ImGui::Dummy(ImVec2(0,2));
#endif
            ImGui::SeparatorText("EXIBICAO");
            if(ImGui::Checkbox("Mostrar somente novidades",&st.novidades_only)) {
                st.selected_item_id=0;st.selected_card_key.clear();st.show_camos=false;
            }
            ImGui::Checkbox("Fundo opaco",&st.opaque_background);
            ImGui::Dummy(ImVec2(0,2));
            ImGui::Separator();
            ImGui::PushFont(c.font_small);
            ImGui::AlignTextToFramePadding();ImGui::TextDisabled("INSERT ou F7 abre/fecha o menu");
            ImGui::PopFont();
            ImGui::SameLine(ImGui::GetContentRegionMax().x-150);
#ifndef SKINCHANGER_CATALOG_VIEWER
            ImGui::BeginDisabled(c.bridge.busy());
#endif
            if(ImGui::Button("Encerrar aplicativo",ImVec2(150,0)))st.unload_requested=true;
#ifndef SKINCHANGER_CATALOG_VIEWER
            ImGui::EndDisabled();
#endif
        }
        ImGui::End();ImGui::PopStyleVar(4);
    }
    ImGui::End();
}
void load_settings(Context& c,const std::string& dir) {
    std::ifstream f(dir+"/menu_key.cfg");int key=0;if(f>>key&&key>0&&key<256)c.state.menu_key=key;
#ifndef SKINCHANGER_CATALOG_VIEWER
    {
        config::Config last;std::string error;
        const auto path=config::path_for(dir,config::kAutosaveName);
        if(GetFileAttributesA(path.c_str())!=INVALID_FILE_ATTRIBUTES) {
            if(config::read(path,kCategoryCount,last,error)) {
                const auto accepted=apply_config(c,last);
                if(accepted)c.state.config_message="Ultima sessao restaurada: "+std::to_string(accepted)+" skin(s).";
            } else c.state.config_message="Ultima sessao ignorada: "+error+".";
        }
    }
#endif
    std::ifstream favorites(dir+"/favorites.cfg");
    if (!favorites) return;
    c.state.favorites.clear();
    std::string line;
    while(std::getline(favorites,line)) {
        const auto first=line.find_first_not_of(" \t\r");
        if(first==std::string::npos)continue;
        const auto value=line.substr(first,line.find_last_not_of(" \t\r")-first+1);
        if(value.find_first_not_of("0123456789")!=std::string::npos)continue;
        try { const auto id=std::stoull(value);if(id)c.state.favorites.insert(id); }
        catch(const std::exception&) {}
    }
}
void save_settings(const Context& c,const std::string& dir) {
    const auto save=[&](const char* name,const std::string& content) {
        const auto destination=std::filesystem::path(dir)/name;
        const auto temporary=std::filesystem::path(destination.wstring()+L"."+
            std::to_wstring(GetCurrentProcessId())+L".tmp");
        std::ofstream stream(temporary,std::ios::binary|std::ios::trunc);
        if(!stream)return;
        stream<<content;stream.close();
        if(!stream || !MoveFileExW(temporary.c_str(),destination.c_str(),
                MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temporary.c_str());
            OutputDebugStringA("Falha ao salvar configuracao; arquivo anterior preservado.\n");
        }
    };
    save("menu_key.cfg",std::to_string(c.state.menu_key)+"\n");
    std::vector<uint64_t> ids(c.state.favorites.begin(),c.state.favorites.end());
    std::sort(ids.begin(),ids.end());
    std::string favorites;
    for(auto id:ids)favorites+=std::to_string(id)+"\n";
    save("favorites.cfg",favorites);
#ifndef SKINCHANGER_CATALOG_VIEWER
    std::string error;
    if(!config::write(config::path_for(dir,config::kAutosaveName),capture_config(c),error))
        OutputDebugStringA(("Falha ao salvar a ultima sessao: "+error+"\n").c_str());
#endif
}
void shutdown(Context& c) {
    if(c.logo)c.logo->Release();c.logo=nullptr;
    for(auto*& t:c.tab_icon){if(t)t->Release();t=nullptr;}
    c.textures.shutdown();c.catalog_images.shutdown();
}
} } // namespace skinchanger::ui
