// Exercise the ClassInfo save and restore API that Logic uses, without UI.
#include "AuTestHost.h"

int main(int argc, char** argv) {
    try {
        if (argc != 3 && argc != 4)
            throw std::runtime_error("usage: AuStateSmokeTest project.json saved-project.zip [path/to/RetroPlugMac.component]");
        auto component = retroPlugComponent(argc == 4 ? argv[3] : nullptr);
        Unit first(component);
        loadProject(first, argv[1]);
        first.render(350); // Boot the ROM before delivering MIDI.
        // The input can itself be a snapshot of the test note. The
        // cartridge ignores a second note-on of the same held pitch.
        check(MusicDeviceMIDIEvent(first.unit, 0x80, 60, 0, 0), "release old note");
        first.render(8);
        check(MusicDeviceMIDIEvent(first.unit, 0x90, 60, 100, 0), "MIDI note on");
        double originalPeak = first.render(5);
        auto saved = first.save();
        auto savedData = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)saved, CFSTR("data"));
        if (!savedData || CFDataGetLength(savedData) <= 4)
            throw std::runtime_error("saved state contains no project");
        int32_t savedSize = 0;
        std::memcpy(&savedSize, CFDataGetBytePtr(savedData), sizeof(savedSize));
        if (savedSize <= 0 || savedSize != CFDataGetLength(savedData) - 4)
            throw std::runtime_error("invalid serialized project length");
        std::ofstream output(argv[2], std::ios::binary);
        output.write((const char*)CFDataGetBytePtr(savedData) + 4, savedSize);
        if (!output) throw std::runtime_error("cannot write saved project");
        output.close();
        double continuationPeak = first.render(5);
        Unit second(component);
        second.restore(saved);
        CFRelease(saved);
        double restoredPeak = second.render(5);
        std::cout << "original_peak=" << originalPeak << " continuation_peak=" << continuationPeak
                  << " restored_peak=" << restoredPeak
                  << " saved_project_bytes=" << savedSize << std::endl;
        if (originalPeak < 0.0001 || restoredPeak < 0.0001)
            throw std::runtime_error("expected MIDI-driven sound before and after restoration");
        std::cout << "PASS: ROM playback and AU state restore into a fresh instance" << std::endl;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << std::endl;
        return 1;
    }
}
