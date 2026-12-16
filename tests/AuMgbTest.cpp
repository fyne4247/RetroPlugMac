// Run through tests/run_mgb_tests.py. No installation or Logic session needed.
#include "AuTestHost.h"

static void require(bool ok, const char* error) {
    if (!ok) throw std::runtime_error(error);
}

static double peak(const std::vector<float>& data, size_t a, size_t b) {
    require(a < b && b <= data.size(), "invalid analysis interval");
    double value = 0;
    for (size_t i = a; i < b; ++i) value = std::max(value, std::abs(double(data[i])));
    return value;
}

static void note(Unit& au, int channel, bool on, int velocity, unsigned offset = 0) {
    check(MusicDeviceMIDIEvent(au.unit, (on ? 0x90 : 0x80) + channel - 1, 65,
                               on ? velocity : 0, offset), "send MIDI");
}

static void boot(Unit& au, const char* project, unsigned rate) {
    loadProject(au, project);
    au.render(4 * rate / 512 + 1);
    require(au.render(4) < 0.001, "ROM still sounding before note");
}

static void checkEdges(Unit& raw, Unit& soft, unsigned rate, unsigned frames) {
    const unsigned hold = rate / 8 / frames + 1;
    const unsigned rest = rate / 10 / frames + 1;
    for (int channel : {1, 2, 3, 4}) {
        std::vector<float> a, b;
        for (auto* unit : {&raw, &soft}) {
            auto* data = unit == &raw ? &a : &b;
            note(*unit, channel, true, 8);
            unit->render(hold, data, frames);
            note(*unit, channel, false, 0);
            unit->render(rest, data, frames);
            require(unit->render(2) < 0.001, "stuck or leaking voice after note-off");
        }
        const size_t edge = rate / 40;
        const size_t end = hold * frames;
        double attack = peak(a, 0, edge), softened = peak(b, 0, edge);
        double body = peak(a, edge, rate / 22), steady = peak(b, edge, rate / 22);
        double release = peak(a, end, end + edge), tail = peak(b, end, end + edge);
        std::cout << "channel=" << channel << " attack=" << attack << "/" << softened
                  << " sustain=" << body << "/" << steady << " release=" << release << "/" << tail << '\n';
        require(body > 0.001 && steady > 0.001, "no sounding note");
        require(steady > body * 0.85 && steady < body * 1.15, "sustained note level changed");
        if (channel == 1 || channel == 2) {
            require(softened < attack * 0.25, "pulse start still has a large spike");
            require(tail < release * 0.25, "pulse release still has a large spike");
        }
    }
}

// The DAW may put both a note-off and a new note into one block.
// An offset near the end of the block must survive any serial backlog.
static void checkOffset(Unit& au, unsigned rate) {
    constexpr unsigned offset = 450;
    std::vector<float> data;
    note(au, 2, true, 96, offset);
    au.render(4, &data);
    require(peak(data, 0, offset) < 0.001, "MIDI played before requested sample");
    require(peak(data, offset, data.size()) > 0.02, "late-block MIDI event lost");
    note(au, 2, false, 0);
    au.render(rate / 5120 + 2);
    require(au.render(2) < 0.001, "late-block note stuck");
}

int main(int argc, char** argv) {
    try {
        if (argc != 7) throw std::runtime_error("usage: AuMgbTest bundle stock.json soft.json rate frames mixed.json");
        const unsigned rate = std::stoul(argv[4]);
        const unsigned frames = std::stoul(argv[5]);
        require(rate >= 22050 && rate <= 192000 && frames > 0 && frames <= 512, "invalid test format");
        auto component = retroPlugComponent(argv[1]);
        Unit raw(component, rate), soft(component, rate);
        boot(raw, argv[2], rate);
        boot(soft, argv[3], rate);
        checkEdges(raw, soft, rate, frames);
        checkOffset(raw, rate);
        checkOffset(soft, rate);

        // A stored option must take effect in a newly created instance, too.
        auto state = soft.save();
        Unit restored(component, rate);
        restored.restore(state);
        CFRelease(state);
        // MIDI in the first block after restore must reach the restored instance.
        note(restored, 2, true, 8);
        auto level = restored.render(4);
        std::cout << "restored attack=" << level << " body=" << restored.render(4) << '\n';
        require(level > 0.001 && level < 0.04, "soft note setting not restored");
        if (rate == 44100) {
            Unit mixed(component, rate);
            boot(mixed, argv[6], rate);
            note(mixed, 2, true, 96);
            require(mixed.render(10) < 0.001, "MIDI sent to a non-mGB cartridge");
            note(mixed, 6, true, 96);
            require(mixed.render(10) > 0.02, "unselected mGB did not receive its channels");
            note(mixed, 6, false, 0);
            mixed.render(12);
            require(mixed.render(2) < 0.001, "unselected mGB note stuck");
            std::cout << "PASS: mixed project routes only to the correct cartridge\n";
        }
        std::cout << "PASS: quiet mGB notes and saved setting at " << rate << " Hz, " << frames << " frames\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
