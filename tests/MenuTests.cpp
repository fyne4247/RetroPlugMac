// Exercise native menu ownership without opening any GUI or installing the AU.
#include "IGraphics.h"
#include "plugin/view/Menu.h"
#include <cassert>
#include <memory>

int main() {
    using iplug::igraphics::IPopupMenu;
    IPopupMenu popup;
    MenuCallbackMap callbacks;
    bool toggled = false;
    int value = -1;
    std::weak_ptr<int> lifetime;
    {
        auto source = std::make_unique<Menu>();
        auto temporary = std::make_unique<Menu>();
        auto state = std::make_shared<int>(1234);
        lifetime = state;
        temporary->subMenu("Settings")
            .action("Action", [state] { assert(*state == 1234); })
            .select("Toggle", false, [&](bool checked) { toggled = checked; })
            .multiSelect({"A", "B"}, 0, [&](int index) { value = index; })
            .action("Lua", nullptr, true, LUA_AUDIO_MENU_ID_OFFSET);
        mergeMenu(temporary.get(), source.get());
        temporary.reset();
        MenuTool::createMenu(&popup, source.get(), callbacks);
    }
    assert(!lifetime.expired() && callbacks.size() == 4);
    callbacks[0]();
    callbacks[1]();
    callbacks[3]();
    assert(toggled && value == 1);
    auto submenu = popup.GetItem(0)->GetSubmenu();
    assert(submenu && submenu->GetItem(4)->GetTag() == LUA_AUDIO_MENU_ID_OFFSET);
    callbacks.clear();
    assert(lifetime.expired());
    return 0;
}
