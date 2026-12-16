#pragma once

// Test either the registered AU or an uninstalled local build. Registration
// with a supplied factory is private to the test process.
#include <dlfcn.h>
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
    explicit Unit(AudioComponent component, double rate = 44100) {
        check(AudioComponentInstanceNew(component, &unit), "open AU");
        AudioStreamBasicDescription format{};
        format.mSampleRate = rate;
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
    double render(unsigned blocks, std::vector<float>* capture = nullptr, unsigned frames = 512,
                  std::vector<float>* rightCapture = nullptr) {
        if (!frames || frames > 512) throw std::runtime_error("invalid render size");
        double peak = 0;
        for (unsigned block = 0; block < blocks; ++block) {
            float left[512]{}, right[512]{};
            UInt32 size = frames * sizeof(float);
            struct { UInt32 count; AudioBuffer buffers[2]; } buffers{2,
                {{1, size, left}, {1, size, right}}};
            AudioTimeStamp time{};
            time.mSampleTime = sampleTime;
            time.mFlags = kAudioTimeStampSampleTimeValid;
            AudioUnitRenderActionFlags flags = 0;
            check(AudioUnitRender(unit, &flags, &time, 0, frames,
                reinterpret_cast<AudioBufferList*>(&buffers)), "render");
            sampleTime += frames;
            for (unsigned i = 0; i < frames; ++i) {
                if (capture) capture->push_back(left[i]);
                if (rightCapture) rightCapture->push_back(right[i]);
                if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                    throw std::runtime_error("non-finite audio");
                peak = std::max(peak, std::max(std::abs(double(left[i])), std::abs(double(right[i]))));
            }
        }
        return peak;
    }
};


static AudioComponent retroPlugComponent(const char* bundle = nullptr) {
    AudioComponentDescription description{kAudioUnitType_MusicDevice, '2wvF', 'Tmtt', 0, 0};
    if (!bundle) {
        auto component = AudioComponentFindNext(nullptr, &description);
        if (!component) throw std::runtime_error("installed RetroPlugMac AU not found");
        return component;
    }
    // The factory must remain loaded until the process exits.
    auto binary = std::string(bundle) + "/Contents/MacOS/RetroPlugMac";
    auto module = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!module) throw std::runtime_error(dlerror());
    auto factory = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(module, "RetroPlug_Factory"));
    if (!factory) throw std::runtime_error(dlerror());
    auto component = AudioComponentRegister(&description, CFSTR("RetroPlugMac Offline Test"), 772, factory);
    if (!component) throw std::runtime_error("cannot register test AU");
    return component;
}

static void loadProject(Unit& unit, const char* path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot read input project");
    std::vector<char> project((std::istreambuf_iterator<char>(input)), {});
    if (project.empty() || project.size() >= 10 * 1024 * 1024)
        throw std::runtime_error("invalid project size");
    auto empty = unit.save();
    auto seed = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)empty);
    CFRelease(empty);
    const int32_t size = static_cast<int32_t>(project.size());
    std::vector<UInt8> chunk(sizeof(size) + project.size());
    std::memcpy(chunk.data(), &size, sizeof(size));
    std::memcpy(chunk.data() + sizeof(size), project.data(), project.size());
    auto data = CFDataCreate(nullptr, chunk.data(), chunk.size());
    CFDictionarySetValue(seed, CFSTR("data"), data);
    CFRelease(data);
    unit.restore(seed);
    CFRelease(seed);
}
