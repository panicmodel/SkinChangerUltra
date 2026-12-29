#include "catalog.h"
#include <cassert>
#include <iostream>
#include <set>

int main(int argc, char** argv) {
    assert(argc == 2);
    skinchanger::Catalog catalog;
    assert(skinchanger::load_catalog(catalog, argv[1]));
    size_t linked = 0, skins = 0, portraits = 0;
    std::set<uint64_t> heroes;
    for (const auto& entry : catalog.entries) {
        for (const auto& skin : entry.skins) {
            ++skins;
            assert(skin.image_index >= -1 && skin.image_index < 1539);
            if (skin.image_index >= 0) ++linked;
        }
    }
    for (const auto& hero : catalog.characters) {
        assert(heroes.insert(hero.item_id).second);
        assert(hero.base_portrait_index >= -1 && hero.base_portrait_index < 1539);
        if (hero.base_portrait_index >= 0) ++portraits;
        // Avatar de perfil: nao pertence a lista de herois.
        assert(hero.item_id != 6030006150ULL);
    }
    assert(linked >= 2606);
    assert(skins >= 5520);
    size_t melee_skins=0,camouflage_images=0;
    for(int idx:catalog.by_category[static_cast<int>(skinchanger::Category::Melee)])
        melee_skins+=catalog.entries[idx].skins.size();
    assert(melee_skins>=121);
    for(const auto& c:catalog.universal_camos)if(c.image_index>=0)++camouflage_images;
    for(const auto& e:catalog.entries)for(const auto& c:e.camos)if(c.image_index>=0)++camouflage_images;
    assert(camouflage_images==600);
    const auto& sky = catalog.by_category[static_cast<int>(skinchanger::Category::Sky)];
    assert(sky.size() == 1);
    assert(catalog.entries[sky.front()].skins.size() == 29);
    assert(catalog.characters.size() >= 470 && catalog.characters.size() < 600);
    assert(portraits > 0);
    assert(!catalog.universal_camos.empty());
    std::cout << "OK entries=" << catalog.entries.size() << " skins=" << skins
              << " linked=" << linked << " heroes=" << heroes.size()
              << " base_portraits=" << portraits << "\n";
}
