// Input is delivered directly to an offscreen view in a private host. No
// window activation, system-wide events, installation or Logic project.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "AuTestHost.h"

@interface NSView (RetroPlugTest)
- (void)render;
@end

static void exerciseControls(Unit& au, NSView* view, const std::string& dir, bool logic) {
    NSWindow* window = [[NSWindow alloc] initWithContentRect:view.frame styleMask:NSWindowStyleMaskTitled
                                                     backing:NSBackingStoreBuffered defer:NO];
    [window.contentView addSubview:view];
    if (![window makeFirstResponder:view] || ![view respondsToSelector:@selector(render)])
        throw std::runtime_error("cannot focus editor");
    auto tick = [&](int n) {
        for (int i = 0; i < n; ++i) {
            @autoreleasepool {
                [view render];
                au.render(2);
            }
        }
    };
    auto save = [&](const char* label) {
        // On a DMG, allow for the longest cursor path and the edit.
        tick(23);
        NSDictionary* state = CFBridgingRelease(au.save());
        NSData* data = state[@"data"];
        if (data.length <= 4) throw std::runtime_error("empty AU snapshot");
        std::ofstream out(dir + "/" + label + ".zip", std::ios::binary);
        out.write(static_cast<const char*>(data.bytes) + 4, data.length - 4);
        if (!out) throw std::runtime_error("cannot save control test");
    };
    auto key = [&](unsigned code, NSString* chars, bool down) {
        NSEvent* event = [NSEvent keyEventWithType:down ? NSEventTypeKeyDown : NSEventTypeKeyUp
            location:NSZeroPoint modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
            windowNumber:window.windowNumber context:nil characters:chars charactersIgnoringModifiers:chars
            isARepeat:NO keyCode:code];
        if (down) {
            if (![view performKeyEquivalent:event]) throw std::runtime_error("editor ignored key");
        } else [view keyUp:event];
    };
    auto shift = [&](bool down) {
        [view flagsChanged:[NSEvent keyEventWithType:NSEventTypeFlagsChanged location:NSZeroPoint
            modifierFlags:down ? NSEventModifierFlagShift : 0 timestamp:NSProcessInfo.processInfo.systemUptime
            windowNumber:window.windowNumber context:nil characters:@"" charactersIgnoringModifiers:@""
            isARepeat:NO keyCode:56]];
    };
    auto mouse = [&](NSEventType type, CGFloat x, CGFloat y) {
        NSPoint location = [view convertPoint:NSMakePoint(x, y) toView:nil];
        NSEvent* event = [NSEvent mouseEventWithType:type location:location modifierFlags:0
            timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber
            context:nil eventNumber:0 clickCount:1 pressure:1];
        if (type == NSEventTypeLeftMouseDown) [view mouseDown:event];
        else if (type == NSEventTypeLeftMouseDragged) [view mouseDragged:event];
        else [view mouseUp:event];
    };
    auto edit = [&](bool down) { key(logic ? 7 : 2, logic ? @"x" : @"d", down); };
    auto drag = [&](int x, int y, int dx, int dy, const char* label) {
        mouse(NSEventTypeLeftMouseDown, x, y);
        mouse(NSEventTypeLeftMouseDragged, x + dx, y + dy);
        mouse(NSEventTypeLeftMouseUp, x + dx, y + dy);
        save(label);
    };
    tick(5);
    for (int i = 0; i < 2; ++i) {
        key(i, i ? @"s" : @"a", true);
        tick(3);
        check(MusicDeviceMIDIEvent(au.unit, 0xb0, 1, i ? 96 : 32, 0), "mod wheel while holding key");
        check(MusicDeviceMIDIEvent(au.unit, 0x91, 65, 96, 0), "note while holding key");
        if (au.render(6) < 0.02) throw std::runtime_error("MIDI stopped while holding A or S");
        check(MusicDeviceMIDIEvent(au.unit, 0x81, 65, 0, 0), "note off while holding key");
        save(i ? "held-s" : "held-a");
        key(i, i ? @"s" : @"a", false);
        tick(3);
    }
    shift(true);
    tick(3);
    edit(true);
    tick(3);
    edit(false);
    shift(false);
    save("shift");

    // Move to WAV pitch bend and drag three steps, before the next redraw.
    drag(192, 152, 0, -24, "drag");
    edit(true);
    for (int i = 0; i < 2; ++i) {
        key(123, @"\uf702", true);
        key(123, @"\uf702", false);
    }
    // Losing focus instead of receiving the final key-up must release A.
    [window makeFirstResponder:nil];
    save("quick");
    [window makeFirstResponder:view];
    key(125, @"\uf701", true);
    key(125, @"\uf701", false);
    save("moved");
    if (logic) {
        key(0, @"a", true);
        tick(3);
        edit(true);
        tick(4);
        edit(false);
        key(0, @"a", false);
        save("off");
        mouse(NSEventTypeLeftMouseDown, 100, 100);
        mouse(NSEventTypeLeftMouseUp, 100, 100);
        save("awake");
    }
    drag(192, 184, -16, 0, "pan-left");
    drag(192, 184, 0, -16, "pan-both");
    check(MusicDeviceMIDIEvent(au.unit, 0xb2, 1, 96, 0), "wave selection");
    save("wave-midi");
    drag(192, 104, 0, 8, "wave-manual");
    [window makeFirstResponder:nil];
    [view removeFromSuperview];
}

int main(int argc, char** argv) {
    if ((argc != 3 && argc != 5) || !getenv("CFFIXED_USER_HOME")) return 2;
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
                    if (i == 0 && argc == 5) {
                        exerciseControls(au, view, argv[3], std::string(argv[4]) == "logic");
                        au.render(3);
                        continue;
                    }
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
