// Headless editor integration. Uses the real Lua bindings, menu callbacks,
// emulation and UI/audio message queue, without showing a window or using Logic.
#include "luawrapper/UiLuaContext.h"
#include "model/ControllerBus.h"
#include <stdexcept>
#include <filesystem>

static void checkEditor(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

static int findId(Menu& menu, const std::string& name) {
    for (auto* item : menu.getItems()) {
        if (item->getType() == MenuItemType::SubMenu) {
            int id = findId(*static_cast<Menu*>(item), name);
            if (id >= 0) return id;
        } else if (item->getType() == MenuItemType::Select && static_cast<Select*>(item)->getName() == name) {
            return item->getId();
        } else if (item->getType() == MenuItemType::MultiSelect) {
            const auto& names = static_cast<MultiSelect*>(item)->getItems();
            for (size_t i = 0; i < names.size(); ++i)
                if (names[i] == name) return item->getId() + static_cast<int>(i);
        } else if (item->getType() == MenuItemType::Action && static_cast<Action*>(item)->getName() == name) {
            return item->getId();
        }
    }
    return -1;
}

int main(int argc, char** argv) {
    try {
        if (argc != 5) throw std::runtime_error("usage: EditorTests configDir copied.gb replacement.gb test.sav");
        {
            GameboyButtonStream stream;
            stream.hold(-1).hold(ButtonType::MAX);
            checkEditor(!stream.getCount(), "accepted invalid button");
            stream.hold(ButtonType::A);
            for (int i = 0; i < 100; ++i) stream.press(ButtonType::Right);
            stream.releaseAll();
            checkEditor(stream.getCount() == stream.data().presses.size() && !stream.anyHeld() &&
                        !stream.data().presses.back().down && stream.data().presses.back().button == ButtonType::A,
                        "full stream lost the held edit key's release");
        }
        {
            SameBoyPlug cart;
            cart.sendSerialByte(451, 0x92);
            cart.sendSerialByte(451, 65);
            cart.sendSerialByte(451, 80);
            cart.sendSerialByte(300, 0xf8);
            cart.sendSerialByte(451, 0xf8);
            const auto& serial = cart.getState()->serialQueue;
            checkEditor(serial.size() == 5 && serial[0].frame == 300 && serial[0].byte == 0xf8 &&
                        serial[1].byte == 0x92 && serial[2].byte == 65 && serial[3].byte == 80 &&
                        serial[4].byte == 0xf8, "out-of-order clock split a MIDI message");
        }
        micromsg::NodeManager<NodeTypes> bus;
        TimeInfo time;
        AudioController audio(&time, 44100);
        AudioContextProxy proxy(&audio);
        UiLuaContext editor;
        connectControllers(bus, proxy, audio);
        audio.setAudioSettings({2, 0, 44100});
        editor.init(&proxy, argv[1], "");
        proxy.setScriptDirs(argv[1], "");
        auto render = [&](int blocks) {
            for (int i = 0; i < blocks; ++i) {
                float l[512]{}, r[512]{};
                float* outputs[] = {l, r};
                audio.process(outputs, 512);
                proxy.update(0.01);
                editor.update(0.01);
            }
        };
        auto choose = [&](const char* name) {
            editor.onMouseDown(0, 0, MouseMod{false, true});
            std::unique_ptr<Menu> menu(editor.getViewWrapper()->fetchMenu());
            checkEditor(menu != nullptr, "menu disappeared");
            // Both "Add System" and "System" offer "Load ROM...".
            Menu* group = menu.get();
            if (std::string(name) == "Load ROM...") {
                for (auto* item : menu->getItems()) {
                    if (item->getType() == MenuItemType::SubMenu &&
                        static_cast<Menu*>(item)->getName() == "System")
                        group = static_cast<Menu*>(item);
                }
                checkEditor(group != menu.get(), "missing System menu");
            }
            int id = findId(*group, name);
            if (id < LUA_UI_MENU_ID_OFFSET) throw std::runtime_error(std::string("missing menu item ") + name);
            menu.reset();
            editor.onMenuResult(id);
        };

        render(1);
        editor.onDrop(0, 0, argv[2]);
        render(350);
        auto& systems = proxy.getProject()->systems;
        checkEditor(systems.size() == 1 && systems[0]->state == SystemState::Running, "drop failed");
        checkEditor(systems[0]->sameBoySettings.softenMgbNotes, "mGB load should soften notes by default");
        auto keyHint = [&](VirtualKey key, const char* hint) {
            editor.onKey(key, true);
            checkEditor(editor.getViewWrapper()->keyHint == hint, "wrong key hint for active keyboard");
            editor.onKey(key, false);
            render(3);
        };
        choose("Default");
        keyHint(VirtualKeys::A, "Hold D to edit");
        keyHint(VirtualKeys::S, "Hold D to edit");
        keyHint(VirtualKeys::D, "Tap a direction");
        choose("Logic Pro (Z/X/A/S)");
        keyHint(VirtualKeys::A, "Select");
        keyHint(VirtualKeys::S, "All notes off");
        keyHint(VirtualKeys::X, "Tap a direction");
        editor.onKey(VirtualKeys::A, true);
        checkEditor(systems[0]->buttons.anyHeld(), "Select was not held");
        choose("Default");
        checkEditor(!systems[0]->buttons.anyHeld(), "Select stuck across keyboard change");
        editor.onKey(VirtualKeys::A, false);
        systems[0]->state = SystemState::VideoFeedLost;
        choose("Soften mGB note edges");
        checkEditor(!systems[0]->sameBoySettings.softenMgbNotes, "settings locked while audio paused");
        choose("Soften mGB note edges");
        systems[0]->state = SystemState::Running;
        render(3);
        std::cout << "PASS: keyboard profiles, edit hints, held releases and settings while audio is paused\n";
        for (int i = 0; i < 100; ++i) {
            choose("Soften mGB note edges");
            render(1);
            checkEditor(systems[0]->sameBoySettings.softenMgbNotes == (i % 2 != 0), "stale menu value");
        }
        choose("Save .sav As...");
        auto dialog = editor.getViewWrapper()->fetchDialogRequest();
        checkEditor(dialog && dialog->type == DialogType::Save, "no save dialog");
        editor.handleDialogCallback({argv[4]});
        checkEditor(systems[0]->sramData->size() == 32768, "wrong manual save size");

        const auto invalidPath = std::string(argv[4]) + "/cannot-save";
        auto saveTo = [&](const char* action, const std::string& file) {
            choose(action);
            auto request = editor.getViewWrapper()->fetchDialogRequest();
            checkEditor(request && request->type == DialogType::Save && !request->filters.empty(),
                        "missing file type or save prompt");
            editor.handleDialogCallback({file});
            render(4);
        };
        for (const char* action : {"Save .sav As...", "Save State As...", "Save As..."}) {
            saveTo(action, invalidPath);
            auto warning = editor.getViewWrapper()->fetchDialogRequest();
            checkEditor(warning && warning->type == DialogType::Error &&
                        warning->message.find(invalidPath) != std::string::npos, "missing save error");
            checkEditor(systems[0]->sramPath == argv[4] && proxy.getProject()->path.empty(),
                        "a failed save changed the current path");
        }
        const auto archive = std::string(argv[4]) + ".rplg";
        const auto copy = archive + ".rplg";
        saveTo("Save As...", archive);
        checkEditor(proxy.getProject()->path == archive && std::filesystem::file_size(archive) > 1024,
                    "project was not written");
        std::filesystem::copy_file(archive, copy);
        editor.onDrop(0, 0, copy.c_str());
        render(4);
        checkEditor(proxy.getProject()->path == copy && systems.size() == 1 &&
                    systems[0]->sameBoySettings.softenMgbNotes, "a copied project targeted its original");
        choose("Save");
        render(4);
        checkEditor(proxy.getProject()->path == copy && !editor.getViewWrapper()->fetchDialogRequest(),
                    "save after copy failed");
        auto snapshot = editor.saveState();
        checkEditor(snapshot && snapshot->size() > 0, "empty project");
        editor.loadState(snapshot);
        render(2);
        checkEditor(systems.size() == 1 && systems[0]->sameBoySettings.softenMgbNotes, "setting lost");
        checkEditor(proxy.getProject()->path.empty(), "host recall targeted an external project file");
        std::cout << "PASS: save errors, manual project round-trip and copied project isolation\n";
        const auto before = systems[0]->romData;
        editor.onDrop(0, 0, "absent.gb");
        checkEditor(systems.size() == 1 && systems[0]->romData == before, "failed drop replaced ROM");
        auto failure = editor.getViewWrapper()->fetchDialogRequest();
        checkEditor(failure && failure->type == DialogType::Error, "missing drop error");
        choose("Duplicate Selected");
        render(2);
        checkEditor(systems.size() == 2 && systems[1]->sameBoySettings.softenMgbNotes, "duplicate lost setting");
        editor.onKey(VirtualKeys::D, true);
        checkEditor(systems[1]->buttons.anyHeld(), "edit not held on second screen");
        editor.onKey(VirtualKeys::Tab, true);
        editor.onKey(VirtualKeys::Tab, false);
        checkEditor(!systems[1]->buttons.anyHeld() && proxy.getProject()->selectedSystem == 0,
                    "lost key release when switching screens");
        editor.onKey(VirtualKeys::D, false);
        editor.onKey(VirtualKeys::Tab, true);
        editor.onKey(VirtualKeys::Tab, false);
        render(3);
        choose("Load ROM...");
        dialog = editor.getViewWrapper()->fetchDialogRequest();
        checkEditor(dialog && dialog->type == DialogType::Load, "no load dialog");
        editor.handleDialogCallback({argv[3]});
        render(3);
        checkEditor(systems[1]->romPath == argv[3] && !systems[1]->stateData, "replacement carried a snapshot");
        checkEditor(systems[0]->romData == before && systems[1]->sramData != systems[0]->sramData,
                    "duplicate altered original buffers");
        choose("Remove System");
        render(3);
        checkEditor(systems.size() == 1 && proxy.getProject()->selectedSystem == 0, "removed wrong screen");
        std::cout << "PASS: drop, repeated menus, save, restore, duplicate, replace and remove\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
