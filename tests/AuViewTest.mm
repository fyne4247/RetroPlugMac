// Build a Cocoa editor with a private, in-process AU. No Logic project, window
// activation, plug-in installation or input event synthesis is involved.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "AuTestHost.h"

int main(int argc, char** argv) {
    if (argc != 3 || !getenv("CFFIXED_USER_HOME")) return 2;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        try {
            NSString* path = [NSString stringWithUTF8String:argv[1]];
            NSBundle* bundle = [NSBundle bundleWithPath:path];
            if (!bundle || ![bundle load]) throw std::runtime_error("cannot load staged AU bundle");
            Unit au(retroPlugComponent(argv[1]));
            loadProject(au, argv[2]);
            au.render(350);
            AudioUnitCocoaViewInfo info{};
            UInt32 size = sizeof(info);
            check(AudioUnitGetProperty(au.unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global,
                                       0, &info, &size), "Cocoa editor info");
            NSURL* location = CFBridgingRelease(info.mCocoaAUViewBundleLocation);
            NSString* name = CFBridgingRelease(info.mCocoaAUViewClass[0]);
            Class factory = [bundle classNamed:name];
            if (!factory || ![location.path isEqualToString:bundle.bundlePath])
                throw std::runtime_error("editor factory or bundle path mismatch");
            for (int i = 0; i < 4; ++i) {
                @autoreleasepool {
                    id<AUCocoaUIBase> provider = [[factory alloc] init];
                    NSView* view = [provider uiViewForAudioUnit:au.unit withSize:NSMakeSize(320, 288)];
                    if (!view || view.frame.size.width <= 0 || view.frame.size.height <= 0)
                        throw std::runtime_error("missing or empty editor");
                    NSView* container = [[NSView alloc] initWithFrame:view.frame];
                    [container addSubview:view];
                    au.render(3);
                    [view removeFromSuperview];
                    au.render(3);
                }
            }
            check(MusicDeviceMIDIEvent(au.unit, 0x91, 65, 96, 0), "note after closing editor");
            if (au.render(5) < 0.02) throw std::runtime_error("editor teardown silenced AU");
            std::cout << "PASS: actual Cocoa AU editor opened and closed four times, MIDI still plays\n";
        } catch (const std::exception& error) {
            std::cerr << "FAIL: " << error.what() << '\n';
            return 1;
        }
    }
    return 0;
}
