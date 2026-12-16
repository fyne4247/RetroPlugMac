// Run via tests/run_mgb_tests.py --leaks with an isolated plug-in home.
#include "AuTestHost.h"
#include <dirent.h>

static int descriptorCount() {
    DIR* directory = opendir("/dev/fd");
    if (!directory) throw std::runtime_error("cannot inspect open files");
    int count = 0;
    while (readdir(directory)) ++count;
    closedir(directory);
    return count;
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    try {
        auto component = retroPlugComponent(argv[1]);
        int baseline = 0;
        for (unsigned pass = 0; pass < 35; ++pass) {
            @autoreleasepool {
                Unit instance(component);
                loadProject(instance, argv[2]);
                // Some hosts inspect or replace an instrument before playback.
                if (pass % 3) instance.render(12);
            }
            // Allow first-use initialization of system frameworks and the log.
            if (pass == 4) baseline = descriptorCount();
        }
        const int after = descriptorCount();
        if (after > baseline)
            throw std::runtime_error("open files grew from " + std::to_string(baseline)
                                     + " to " + std::to_string(after));
        std::cout << "PASS: 35 plug-in lifetimes, " << after
                  << " descriptors after warm-up and disposal (" << baseline << " at warm-up)\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << "\n";
        return 1;
    }
}
