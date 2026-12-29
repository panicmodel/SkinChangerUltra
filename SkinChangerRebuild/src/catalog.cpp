// language: C++, file: catalog.cpp
// Table parsing for the shipped dumps.
//
// The three tables the original reads out of shared/dumper/data:
//   skins_catalogo.csv  master list, 19 columns, UTF-8 BOM
//   skins_armas_novas.csv  authoritative sub_type for the newer weapons
//   personagens_lista.txt  hero roster (the CSV column is blank for heroes)
//
// sub_type -> tab, read straight out of the shipped values:
//   510 rifle | 520 smg | 530 shotgun | 540 sniper | 550 pistol | 560 melee
#include "catalog.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <unordered_map>
#ifdef SKINCHANGER_CATALOG_VIEWER
#include "../viewer/resources.h"
#endif

namespace skinchanger {
namespace {

std::string read_catalog_file(const std::string& path) {
#ifdef SKINCHANGER_CATALOG_VIEWER
    const auto name = path.substr(path.find_last_of('/') + 1);
    static constexpr std::pair<std::string_view, int> files[] = {
        {"skins_catalogo.csv", RES_SKINS},
        {"skins_armas_novas.csv", RES_WEAPONS},
        {"personagens_lista.txt", RES_HEROES},
        {"vinculos_imagens.csv", RES_IMAGE_LINKS},
        {"retratos_herois.csv", RES_PORTRAITS},
        {"fotos_artefatos.csv", RES_ARTIFACTS},
    };
    for (const auto& file : files)
        if (name == file.first) return std::string(viewer::resource(file.second));
    return {};
#else
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    std::ostringstream data;
    data << input.rdbuf();
    return data.str();
#endif
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(std::string s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

uint64_t to_u64(const std::string& s) {
    const auto value = trim(s);
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos) return 0;
    try { return std::stoull(value); } catch (...) { return 0; }
}

int to_i(const std::string& s) {
    if (s.empty()) return -1;
    try {
        const auto value = trim(s);
        size_t consumed = 0;
        const int result = std::stoi(value, &consumed);
        return consumed == value.size() ? result : -1;
    } catch (...) { return -1; }
}

// Minimal RFC4180 reader: quoted fields, embedded commas, CRLF, UTF-8 BOM.
class CsvReader {
public:
    explicit CsvReader(const std::string& path) : data_(read_catalog_file(path)) {
        if (data_.empty()) return;
        if (data_.size() >= 3 && static_cast<unsigned char>(data_[0]) == 0xEF &&
            static_cast<unsigned char>(data_[1]) == 0xBB &&
            static_cast<unsigned char>(data_[2]) == 0xBF) {
            data_.erase(0, 3);
        }
        ok_ = true;
    }

    bool ok() const { return ok_; }

    bool next(std::vector<std::string>& out) {
        out.clear();
        if (pos_ >= data_.size()) return false;
        std::string field;
        bool quoted = false;
        bool any = false;
        while (pos_ < data_.size()) {
            const char c = data_[pos_++];
            any = true;
            if (quoted) {
                if (c == '"') {
                    if (pos_ < data_.size() && data_[pos_] == '"') { field += '"'; ++pos_; }
                    else quoted = false;
                } else {
                    field += c;
                }
            } else if (c == '"' && field.empty()) {
                quoted = true;
            } else if (c == ',') {
                out.push_back(field);
                field.clear();
            } else if (c == '\n' || c == '\r') {
                if (c == '\r' && pos_ < data_.size() && data_[pos_] == '\n') ++pos_;
                out.push_back(field);
                return true;
            } else {
                field += c;
            }
        }
        if (quoted) { ok_ = false; out.clear(); return false; }
        if (any) { out.push_back(field); return true; }
        return false;
    }

private:
    std::string data_;
    size_t pos_ = 0;
    bool ok_ = false;
};

using Header = std::unordered_map<std::string, int>;

Header header_index(const std::vector<std::string>& hdr) {
    Header m;
    for (int i = 0; i < static_cast<int>(hdr.size()); ++i) m[trim(hdr[i])] = i;
    return m;
}

std::string get(const std::vector<std::string>& row, const Header& h, const char* key) {
    auto it = h.find(key);
    if (it == h.end() || it->second >= static_cast<int>(row.size())) return {};
    return row[it->second];
}

// Weapon entries are appended in first-seen order and looked up by name.
struct Builder {
    Catalog& cat;
    std::unordered_map<std::string, int> index;   // weapon name -> entries position

    int entry_for(const std::string& weapon, Category fallback) {
        const auto key=lower(trim(weapon));
        auto it = index.find(key);
        if (it != index.end()) return it->second;
        WeaponEntry e;
        e.name = weapon;
        e.category = fallback;
        cat.entries.push_back(std::move(e));
        const int pos = static_cast<int>(cat.entries.size()) - 1;
        index[key] = pos;
        return pos;
    }
};

} // namespace

Category classify_sub_type(int sub_type) {
    switch (sub_type) {
        case 510: return Category::Rifle;
        case 520: return Category::Smg;
        case 530: return Category::Shotgun;
        case 540: return Category::Sniper;
        case 550: return Category::Pistol;
        case 560: return Category::Melee;
        default:  return Category::Rifle;
    }
}

Category classify(const std::string& categoria, const std::string& arma) {
    const std::string cat = lower(trim(categoria));
    const std::string w   = lower(trim(arma));

    if (cat == "faca" || cat == "armas brancas") return Category::Melee;
    if (cat == "avatares" || cat == "personagens") return Category::Character;
    if (cat == "ceus") return Category::Sky;
    // Everything that is not a weapon slot belongs in Special's neighbour tabs only
    // when the game actually sells it as one; stickers/emotes/frames are not tabs.
    if (cat == "adesivos" || cat == "emotes" || cat == "cartoes" || cat == "ornamentos" ||
        cat == "caixas_loot" || cat == "molduras" || cat == "trilhas" || cat == "execucoes" ||
        cat == "miras" || cat == "entradas_time") {
        return Category::Character;   // not a weapon tab; kept out of the weapon columns
    }

    static const char* kSniper[]  = {"m700", "m82", "kar98k", "awm", "svd", "mosin", "kala", "bow"};
    static const char* kShotgun[] = {"m1887", "mp155", "origin-12", "s686", "aa12"};
    static const char* kPistol[]  = {"desert eagle", "glock", "usp", "revolver", "p92",
                                     "m1911", "deagle", "pistol"};
    static const char* kSmg[]     = {"mp5", "mp7", "p90", "uzi", "ump45", "bizon", "vector",
                                     "scorpion", "thompson", "inp-9", "smg"};
    static const char* kMelee[]   = {"axe", "knife", "karambit", "machete", "katana",
                                     "hammer", "bat", "spear", "sickle", "dagger", "bald"};

    for (const char* k : kMelee)   if (w.find(k) != std::string::npos) return Category::Melee;
    for (const char* k : kSniper)  if (w.find(k) != std::string::npos) return Category::Sniper;
    for (const char* k : kShotgun) if (w.find(k) != std::string::npos) return Category::Shotgun;
    for (const char* k : kPistol)  if (w.find(k) != std::string::npos) return Category::Pistol;
    for (const char* k : kSmg)     if (w.find(k) != std::string::npos) return Category::Smg;

    return Category::Rifle;
}

void Catalog::build_indices() {
    for (auto& bucket : by_category) bucket.clear();
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
        by_category[static_cast<int>(entries[i].category)].push_back(i);
    auto& melee = by_category[static_cast<int>(Category::Melee)];
    std::stable_sort(melee.begin(),melee.end(),[&](int a,int b){
        const auto score=[&](int i){
            const auto& skins=entries[i].skins;
            const auto images=std::count_if(skins.begin(),skins.end(),[](const SkinItem& s){return s.image_index>=0;});
            const bool model=std::any_of(skins.begin(),skins.end(),[](const SkinItem& s){return s.image_index>=0&&s.preview_kind!="family";});
            return (model?1.f:0.f)+float(images)/float(std::max<size_t>(skins.size(),1));
        };
        return score(a)>score(b);
    });
}

std::vector<int> Catalog::filter(const std::vector<int>& pool, const std::string& needle) const {
    if (needle.empty()) return pool;
    const std::string n = lower(needle);
    std::vector<int> out;
    out.reserve(pool.size());
    for (int idx : pool) {
        if (lower(entries[idx].name).find(n) != std::string::npos) out.push_back(idx);
    }
    return out;
}

static bool load_catalog_impl(Catalog& out, const std::string& dir) {
    bool any = false;
    Builder b{out, {}};

    // ---- master table ---------------------------------------------------
    {
        CsvReader r(dir + "/skins_catalogo.csv");
        std::vector<std::string> row;
        if (r.ok() && r.next(row)) {
            const Header h = header_index(row);
            for (const char* column : {"categoria", "arma", "nome", "item_id"})
                if (h.find(column) == h.end()) return false;
            while (r.next(row)) {
                const std::string categoria = trim(get(row, h, "categoria"));
                const std::string arma      = trim(get(row, h, "arma"));
                const std::string nome      = trim(get(row, h, "nome"));
                const uint64_t    id        = to_u64(get(row, h, "item_id"));
                if (id == 0 || nome.empty()) continue;
                if (categoria != "arma" && categoria != "faca" && categoria != "camos" &&
                    categoria != "striker" && categoria != "ceus") continue;

                const std::string reason = trim(get(row, h, "unavailable_reason"));
                const std::string variant = trim(get(row, h, "variant_label"));
                const int level = to_i(get(row, h, "level"));

                if (categoria == "camos") {
                    CamoItem c;
                    c.item_id = id;
                    c.name    = nome;
                    c.all_weapons = (lower(arma) == "todas as armas");
                    if (c.all_weapons) {
                        out.universal_camos.push_back(std::move(c));
                    } else if (!arma.empty()) {
                        const int pos = b.entry_for(arma, classify(categoria, arma));
                        out.entries[pos].camos.push_back(std::move(c));
                    }
                    continue;
                }

                if (categoria == "striker") {
                    Character ch;
                    ch.is_new = get(row,h,"novo") == "1";
                    ch.item_id   = id;
                    ch.hero      = to_i(get(row, h, "hero_id"));
                    ch.hero_skin = to_i(get(row, h, "hero_skin_id"));
                    ch.name      = nome;
                    ch.variant   = variant;
                    ch.level     = level;
                    ch.unavailable = !reason.empty();
                    out.characters.push_back(std::move(ch));
                    continue;
                }

                if (arma.empty() && categoria != "ceus") continue;
                const Category cat = classify(categoria, arma);
                if (cat == Category::Character) continue;         // stickers, emotes, frames

                const int pos = b.entry_for(categoria == "ceus" ? "Ceu" : arma, cat);
                if(categoria=="faca") { out.entries[pos].melee_explicit=true; out.entries[pos].category=Category::Melee; }
                SkinItem s;
                s.is_new = get(row,h,"novo") == "1";
                s.item_id     = id;
                s.name        = nome;
                s.variant     = variant;
                s.level       = level;
                s.variant_set = to_i(get(row,h,"variant_set"));
                s.unavailable = !reason.empty();
                out.entries[pos].skins.push_back(std::move(s));
            }
            if (!r.ok()) return false;
            any = !out.entries.empty() || !out.characters.empty() || !out.universal_camos.empty();
        }
    }
    if (!any) return false;

    // ---- authoritative sub_type ----------------------------------------
    {
        CsvReader r(dir + "/skins_armas_novas.csv");
        std::vector<std::string> row;
        if (r.ok() && r.next(row)) {
            const Header h = header_index(row);
            std::unordered_map<std::string, Category> by_weapon;
            while (r.next(row)) {
                const std::string arma = trim(get(row, h, "arma"));
                if (arma.empty()) continue;
                const int subtype = to_i(get(row, h, "sub_type"));
                if (subtype != 510 && subtype != 520 && subtype != 530 &&
                    subtype != 540 && subtype != 550 && subtype != 560) continue;
                by_weapon[lower(trim(arma))] = classify_sub_type(subtype);
            }
            for (auto& e : out.entries) {
                auto it = by_weapon.find(lower(trim(e.name)));
                if (it != by_weapon.end() && !e.melee_explicit && e.category != Category::Sky)
                    e.category = it->second;
            }
            any = true;
        }
    }

    // ---- hero roster ----------------------------------------------------
    {
#ifdef SKINCHANGER_CATALOG_VIEWER
        const auto roster = read_catalog_file(dir + "/personagens_lista.txt");
        std::istringstream f(roster);
        if (!roster.empty())
#else
        std::ifstream f(dir + "/personagens_lista.txt", std::ios::binary);
        if (f)
#endif
        {
            std::string line;
            std::getline(f, line);
            while (std::getline(f, line)) {
                if (line.empty() || line[0] == '#') continue;
                std::vector<std::string> parts;
                std::stringstream ss(line);
                std::string cell;
                while (std::getline(ss, cell, ',')) parts.push_back(trim(cell));
                if (parts.size() < 3) continue;
                const uint64_t id = to_u64(parts[0]);
                if (id == 0) continue;
                const bool exists = std::any_of(out.characters.begin(), out.characters.end(),
                                                [id](const Character& c) { return c.item_id == id; });
                if (exists) continue;
                Character ch;
                ch.item_id = id;
                ch.hero    = to_i(parts[1]);
                ch.name    = parts[2].empty() || parts[2] == "?"
                                 ? ("Hero " + std::to_string(ch.hero)) : parts[2];
                out.characters.push_back(std::move(ch));
            }
            any = true;
        }
    }

    // Stable ordering so the columns do not shuffle between runs.
    {
        CsvReader r(dir + "/vinculos_imagens.csv");
        std::vector<std::string> row;
        std::unordered_map<uint64_t, std::pair<int,std::string>> links;
        if (r.ok() && r.next(row)) {
            const Header h = header_index(row);
            while (r.next(row)) {
                const auto id = to_u64(get(row, h, "item_id"));
                if (id) links[id] = {to_i(get(row, h, "image_index")),get(row,h,"preview_kind")};
            }
        }
        for (auto& e : out.entries) for (auto& s : e.skins) {
            const auto it = links.find(s.item_id);
            if (it != links.end()) { s.image_index = it->second.first; s.preview_kind = it->second.second; }
        }
        for (auto& e : out.entries) for (auto& c : e.camos) {
            const auto it = links.find(c.item_id); if(it != links.end()) c.image_index = it->second.first;
        }
        for (auto& c : out.universal_camos) {
            const auto it = links.find(c.item_id); if(it != links.end()) c.image_index = it->second.first;
        }
    }
    {
        CsvReader r(dir + "/retratos_herois.csv");
        std::vector<std::string> row;
        std::unordered_map<int, int> portraits;
        if (r.ok() && r.next(row)) {
            const Header h = header_index(row);
            while (r.next(row)) portraits[to_i(get(row, h, "hero_id"))] =
                to_i(get(row, h, "image_index"));
        }
        for (auto& ch : out.characters) {
            const auto it = portraits.find(ch.hero);
            if (it != portraits.end()) ch.base_portrait_index = it->second;
        }
    }
    {
        CsvReader r(dir+"/fotos_artefatos.csv");std::vector<std::string> row;
        if(r.ok()&&r.next(row)){
            const Header h=header_index(row);
            while(r.next(row)){
                const auto id=to_u64(get(row,h,"item_id"));
                for(auto& e:out.entries)if(std::any_of(e.skins.begin(),e.skins.end(),[&](const auto& s){return s.item_id==id;}))
                    e.model_photos.push_back({to_i(get(row,h,"image_index")),to_u64(get(row,h,"model_id"))});
            }
        }
    }
    std::stable_sort(out.characters.begin(), out.characters.end(),
              [](const Character& a, const Character& b) {
                  if(a.name!=b.name)return a.name<b.name;
                  if(a.level!=b.level)return a.level<b.level;
                  return a.variant<b.variant;
              });
    for (auto& e : out.entries) {
        std::stable_sort(e.skins.begin(), e.skins.end(),
                  [](const SkinItem& a, const SkinItem& b) {
                      if ((a.image_index>=0)!=(b.image_index>=0)) return a.image_index>=0;
                      if (a.name!=b.name) return a.name<b.name;
                      if (a.level!=b.level) return a.level<b.level;
                      return a.variant<b.variant;
                  });
        std::sort(e.camos.begin(), e.camos.end(),
                  [](const CamoItem& a, const CamoItem& b) { return a.name < b.name; });
    }
    std::sort(out.universal_camos.begin(), out.universal_camos.end(),
              [](const CamoItem& a, const CamoItem& b) { return a.name < b.name; });

    out.build_indices();
    return any;
}

bool load_catalog(Catalog& out, const std::string& dir) {
    Catalog next;
    if (!load_catalog_impl(next, dir)) return false;
    out = std::move(next);
    return true;
}

} // namespace skinchanger
