// Capture real mGB playback for the local bank browser. No audio device or
// Logic session is required. The caller supplies an isolated test home.
#include "AuTestHost.h"
#include <filesystem>

namespace {
constexpr unsigned rate = 44100;
constexpr unsigned note = 57; // Stock mGB's wave channel sounds near 220 Hz here.
constexpr unsigned lead = rate / 4;

void midi(Unit& au, unsigned status, unsigned key, unsigned value, unsigned offset = 0) {
    check(MusicDeviceMIDIEvent(au.unit, status | 2, key, value, offset), "wave MIDI");
}

struct Recording {
    std::vector<float> left, right;
    void append(Unit& au, unsigned count) {
        for (unsigned n = 0; n < count; n += 512) {
            au.render(1, &left, std::min(512u, count - n), &right);
        }
    }
    void finish(Unit& au, const std::filesystem::path& path) {
        midi(au, 0x80, note, 0);
        append(au, rate / 5);
        std::ofstream stream(path, std::ios::binary);
        double signal = 0;
        for (size_t i = 0; i < left.size(); ++i) {
            float pair[]{left[i], right[i]};
            stream.write(reinterpret_cast<char*>(pair), sizeof(pair));
            if (i > rate / 20 && i < rate / 5) signal += left[i] * left[i] + right[i] * right[i];
            if (std::abs(left[i]) >= 1 || std::abs(right[i]) >= 1)
                throw std::runtime_error("clipped sample in " + path.string());
        }
        stream.close();
        if (!stream || signal < 0.001 || au.render(4) > 0.001)
            throw std::runtime_error("silent, stuck or unwritten sample in " + path.string());
    }
};

void cue(Unit& au, unsigned control, unsigned value) {
    midi(au, 0xb0, control, value);
    au.render(6);
    midi(au, 0x90, note, 120);
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("usage: AuWavePreview bundle project.json output-dir");
        const std::filesystem::path root(argv[3]);
        Unit au(retroPlugComponent(argv[1]), rate);
        loadProject(au, argv[2]);
        au.render(440);
        for (unsigned slot = 0; slot < 64; ++slot) {
            cue(au, 1, slot * 2);
            Recording sound;
            sound.append(au, rate * 4 / 5);
            sound.finish(au, root / ("slot-" + std::to_string(slot) + ".f32"));
        }
        for (unsigned seconds : {1, 4}) {
            cue(au, 2, 0);
            Recording sound;
            sound.append(au, lead);
            const unsigned total = rate * seconds;
            unsigned cc = 1;
            for (unsigned block = 0; block < total + lead; block += 512) {
                const auto end = std::min(block + 512, total + lead);
                while (cc <= 127 && cc * total / 127 < end) {
                    midi(au, 0xb0, 2, cc, cc * total / 127 - block);
                    ++cc;
                }
                sound.append(au, end - block);
            }
            sound.finish(au, root / ("sweep-" + std::to_string(seconds) + ".f32"));
        }
        std::cout << "PASS: 64 stereo notes and 1 s / 4 s CC2 sweeps\n";
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
