#include "Shell.h"

#import <Foundation/Foundation.h>
#import <AppKit/NSWorkspace.h>

void openShellFolder(const tstring& path) {
    NSString* directory = [NSString stringWithUTF8String:path.c_str()];
    if (directory) {
        NSURL* url = [NSURL fileURLWithPath:directory isDirectory:YES];
        [[NSWorkspace sharedWorkspace] openURL:url];
    }
}
