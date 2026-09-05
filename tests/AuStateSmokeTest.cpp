// Run against the installed AU, with a local RetroPlug project JSON as input.
// This exercises the same ClassInfo save/restore API used by Logic, without UI.
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

static void check(OSStatus status, const char* operation) {
    if (status != noErr)
        throw std::runtime_error(std::string(operation) + ": " + std::to_string(status));
}

struct Unit {
    AudioUnit unit = nullptr;
    double sampleTime = 0;
    explicit Unit(AudioComponent component) {
        check(AudioComponentInstanceNew(component, &unit), "open AU");
        AudioStreamBasicDescription format{};
        format.mSampleRate = 44100;
        format.mFormatID = kAudioFormatLinearPCM;
        format.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
        format.mBytesPerPacket = format.mBytesPerFrame = sizeof(float);
        format.mFramesPerPacket = 1;
        format.mChannelsPerFrame = 2;
        format.mBitsPerChannel = 32;
        check(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat,
            kAudioUnitScope_Output, 0, &format, sizeof(format)), "set stereo format");
        UInt32 frames = 512;
        check(AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice,
            kAudioUnitScope_Global, 0, &frames, sizeof(frames)), "set block size");
        check(AudioUnitInitialize(unit), "initialize AU");
    }
    ~Unit() { if (unit) { AudioUnitUninitialize(unit); AudioComponentInstanceDispose(unit); } }
    CFPropertyListRef save() {
        CFPropertyListRef state = nullptr;
        UInt32 size = sizeof(state);
        check(AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo,
            kAudioUnitScope_Global, 0, &state, &size), "save AU state");
        if (!state) throw std::runtime_error("missing AU state");
        return state;
    }
    void restore(CFPropertyListRef state) {
        check(AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo,
            kAudioUnitScope_Global, 0, &state, sizeof(state)), "restore AU state");
    }
    double render(unsigned blocks) {
        double peak = 0;
        for (unsigned block = 0; block < blocks; ++block) {
            float left[512]{}, right[512]{};
            struct { UInt32 count; AudioBuffer buffers[2]; } buffers{2,
                {{1, sizeof(left), left}, {1, sizeof(right), right}}};
            AudioTimeStamp time{};
            time.mSampleTime = sampleTime;
            time.mFlags = kAudioTimeStampSampleTimeValid;
            AudioUnitRenderActionFlags flags = 0;
            check(AudioUnitRender(unit, &flags, &time, 0, 512,
                reinterpret_cast<AudioBufferList*>(&buffers)), "render");
            sampleTime += 512;
            for (unsigned i = 0; i < 512; ++i) {
                if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                    throw std::runtime_error("non-finite audio");
                peak = std::max(peak, std::max(std::abs(double(left[i])), std::abs(double(right[i]))));
            }
        }
        return peak;
    }
};

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("usage: AuStateSmokeTest project.json saved-project.zip");
        std::ifstream input(argv[1], std::ios::binary);
        if (!input) throw std::runtime_error("cannot read input project");
        std::vector<char> project((std::istreambuf_iterator<char>(input)), {});
        AudioComponentDescription description{kAudioUnitType_MusicDevice, '2wvF', 'Tmtt', 0, 0};
        auto component = AudioComponentFindNext(nullptr, &description);
        if (!component) throw std::runtime_error("installed RetroPlugMac AU not found");
        Unit first(component);
        auto empty = first.save();
        auto seed = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)empty);
        CFRelease(empty);
        const int32_t size = static_cast<int32_t>(project.size());
        std::vector<UInt8> chunk(sizeof(size) + project.size());
        std::memcpy(chunk.data(), &size, sizeof(size));
        std::memcpy(chunk.data() + sizeof(size), project.data(), project.size());
        auto data = CFDataCreate(nullptr, chunk.data(), chunk.size());
        CFDictionarySetValue(seed, CFSTR("data"), data);
        CFRelease(data);
        first.restore(seed);
        CFRelease(seed);
        first.render(350); // Boot the ROM before delivering MIDI.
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
