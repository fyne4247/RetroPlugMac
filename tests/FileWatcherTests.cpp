// Apple kqueue backend. Keep all test data away from the user's settings.
#include <FileWatcher/FileWatcher.h>
#include <cassert>
#include <chrono>
#include <dirent.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
#include <unistd.h>

namespace fs = std::filesystem;

static int openDescriptors() {
    DIR* fds = opendir("/dev/fd");
    assert(fds);
    int count = 0;
    while (readdir(fds)) ++count;
    closedir(fds);
    return count;
}

struct Listener : FW::FileWatchListener {
    std::vector<std::pair<std::string, FW::Action>> seen;
    void handleFileAction(FW::WatchID, const FW::String& dir,
                          const FW::String& file, FW::Action action) override {
        assert(fs::path(file).parent_path() == dir);
        seen.emplace_back(file, action);
    }
    void expect(FW::FileWatcher& watcher, const fs::path& file, FW::Action action) {
        for (int attempt = 0; attempt < 50; ++attempt) {
            watcher.update();
            for (const auto& event : seen) {
                if (event.first == file && event.second == action) {
                    seen.clear();
                    return;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        std::cerr << "Missing action " << action << " for " << file.filename() << "\n";
        std::abort();
    }
};

int main() {
    char pattern[] = "/tmp/retroplug-watch-XXXXXX";
    assert(mkdtemp(pattern));
    const fs::path root(pattern);
    const auto input = root / "input";
    fs::create_directory(input);
    const auto config = root / "config.lua";
    const auto last = input / "z.lua";
    const auto fresh = input / "a.lua";
    std::ofstream(config) << "original";
    std::ofstream(last) << "last";
    fs::create_directory_symlink(root, input / "loop");
    Listener listener;
    const int baseline = openDescriptors();
    for (int i = 0; i < 35; ++i) {
        FW::FileWatcher watcher;
        auto id = watcher.addWatch(root.string(), &listener, true);
        assert(openDescriptors() >= baseline + 5); // kqueue, two directories and two files
        if (i == 0) {
            watcher.update();
            assert(listener.seen.empty());
            std::ofstream(fresh) << "added";
            listener.expect(watcher, fresh, FW::Actions::Add);
            std::ofstream(last, std::ios::app) << "modified";
            listener.expect(watcher, last, FW::Actions::Modified);
            const auto replacement = root / "temporary";
            std::ofstream(replacement) << "new content";
            fs::rename(replacement, config);
            listener.expect(watcher, config, FW::Actions::Modified);
            std::ofstream(config, std::ios::app) << "changed again";
            listener.expect(watcher, config, FW::Actions::Modified);
            fs::remove(fresh);
            listener.expect(watcher, fresh, FW::Actions::Delete);
            fs::remove(last);
            listener.expect(watcher, last, FW::Actions::Delete);
            std::ofstream(last) << "again";
            listener.expect(watcher, last, FW::Actions::Add);
        }
        if (i % 2) {
            watcher.removeWatch(id);
            assert(openDescriptors() == baseline + 1);
        }
    }
    assert(openDescriptors() == baseline);
    assert(listener.seen.empty());
    fs::remove_all(root);
    std::cout << "PASS: settings reload, atomic replacement and descriptor cleanup\n";
}
