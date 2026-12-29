// language: C++, file: catalog.h
// Data model rebuilt from the shipped table layout, not invented.
//
// Decompiled shape (FUN_14003d4b0): the app keeps a vector of weapon records
// with 0x60 stride at DAT_14128e550. Each record is
//   +0x00 std::string name      weapon name ("MP5")
//   +0x40 pointer               camo table for this weapon (null when none)
//   +0x48 vector<0x38>          per-weapon skins
// and the right-hand pane renders *one* of those two, chosen per weapon:
//   camo table present -> "%s:%u camuflagens disponiveis" + camo grid
//   camo table absent  -> "%s:%d skins disponiveis"       + skin grid
// The left column lists the weapon records ("Armas:%d arma%s nesta categoria").
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace skinchanger {

enum class Category : int { Rifle = 0, Smg, Sniper, Shotgun, Pistol, Sky, Melee, Character, Count };

// Tab order fixed by the table at .data 0x14069cca0 (8 x 0x20):
//   +0x00 upper label, +0x08 display label, +0x10 unused, +0x18 icon object
inline constexpr int kCategoryCount = static_cast<int>(Category::Count);

inline const char* kCategoryUpper[kCategoryCount] = {
    "Rifle", "SMG", "Sniper", "Shotgun", "Pistola", "Ceu", "Brancas", "Herois"
};
inline const char* kCategoryLabel[kCategoryCount] = {
    "Rifles", "SMG", "Sniper", "Shotgun", "Pistola", "Ceu", "Facas e armas brancas", "Herois"
};

struct SkinItem {
    bool        is_new = false;
    std::string preview_kind;
    int         image_index = -1;
    uint64_t    item_id = 0;
    std::string name;              // "AK47 - Abyss"
    std::string variant;           // "Nivel 2" when the row carries one
    int         level = -1;
    int         variant_set = -1;
    bool        unavailable = false;
};

// A camo row: either bound to one weapon or to every weapon.
struct CamoItem {
    int image_index = -1;
    uint64_t    item_id = 0;
    std::string name;
    bool        all_weapons = false;
};

struct WeaponEntry {
    struct ModelPhoto { int image_index=-1; uint64_t model_id=0; };
    std::vector<ModelPhoto> model_photos;
    bool                melee_explicit = false;
    std::string          name;      // "MP5"
    Category             category = Category::Rifle;
    std::vector<SkinItem> skins;    // +0x48 table
    std::vector<CamoItem> camos;    // +0x40 table (empty => skin mode)
};

struct Character {
    bool        is_new = false;
    std::string variant;
    int         level = -1;
    int         base_portrait_index = -1;
    uint64_t    item_id = 0;
    int         hero = 0;
    int         hero_skin = 0;
    std::string name;
    bool        unavailable = false;
};

struct Catalog {
    std::vector<WeaponEntry> entries;              // grouped, per category index
    std::vector<CamoItem>    universal_camos;      // "Todas as armas"
    std::vector<Character>   characters;
    std::vector<int>         by_category[kCategoryCount];

    void build_indices();
    // Case-insensitive substring match, mirroring FUN_14003a680's filter pass.
    std::vector<int> filter(const std::vector<int>& pool, const std::string& needle) const;
};

// Reads every table from `dir`. Returns false when nothing could be parsed.
bool load_catalog(Catalog& out, const std::string& dir);

// Maps the game's `categoria` / `arma` column onto the eight shipped tabs.
Category classify(const std::string& categoria, const std::string& arma);

// sub_type -> tab, taken from skins_armas_novas.csv (the authoritative column).
Category classify_sub_type(int sub_type);

} // namespace skinchanger
