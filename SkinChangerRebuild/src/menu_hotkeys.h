#pragma once
namespace skinchanger {
struct MenuHotkeys {
    bool insert_held = false, f7_held = false, custom_held = false;
    bool update(bool insert, bool f7, bool custom) {
        const bool pressed = (insert && !insert_held) || (f7 && !f7_held) ||
                             (custom && !custom_held);
        insert_held = insert; f7_held = f7; custom_held = custom;
        return pressed;
    }
};
}
