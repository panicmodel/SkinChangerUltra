#include "menu_hotkeys.h"
#include <cassert>
#include <iostream>
int main() {
    skinchanger::MenuHotkeys keys;
    assert(!keys.update(false,false,false));
    assert(keys.update(true,false,true));
    assert(!keys.update(true,false,true));
    assert(!keys.update(false,false,false));
    assert(keys.update(false,true,false));
    assert(!keys.update(false,true,false));
    assert(!keys.update(false,false,false));
    assert(keys.update(true,true,true));
    assert(!keys.update(true,true,true));
    assert(!keys.update(false,false,false));
    assert(keys.update(false,false,true));
    std::cout << "OK: Insert, F7, tecla configurada e pressionamentos simultaneos sem repeticao.\n";
}
