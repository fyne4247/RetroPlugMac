// Exercise the preallocated UI/audio queues without loading a plug-in.
#include "retroplug/micromsg/nodemanager.h"

#include <cassert>
#include <iostream>
#include <memory>

namespace {
enum class Side { UI, Audio, COUNT };
using Value = std::shared_ptr<int>;
struct Set : micromsg::Push<Value> {};
struct Get : micromsg::Request<Value, Value> {};

void queuedLifetime(bool pullAudio, bool pullUI) {
    std::weak_ptr<int> message, reply, callback, handler;
    int delivered = 0;
    {
        micromsg::NodeManager<Side> bus;
        bus.addCall<Set>(1);
        bus.addCall<Get>(1);
        auto* ui = bus.createNode(Side::UI, {Side::Audio});
        auto* audio = bus.createNode(Side::Audio, {Side::UI});
        auto keep = std::make_shared<int>(2);
        handler = keep;
        audio->on<Set>([keep, &delivered](const Value& v) {
            assert(*v == *keep);
            ++delivered;
        });
        audio->on<Get>([&](const Value& v, Value& out) {
            out = std::make_shared<int>(*v * 3);
            reply = out;
            ++delivered;
        });
        bus.start();
        Value payload = std::make_shared<int>(2);
        message = payload;
        assert(ui->push<Set>(Side::Audio, payload));
        auto capture = std::make_shared<int>(6);
        callback = capture;
        assert(ui->remainingRequests() == 1);
        assert(ui->request<Get>(Side::Audio, payload, [&, capture](const Value& v) {
            assert(*v == *capture);
            ++delivered;
        }));
        assert(ui->remainingRequests() == 0);
        payload.reset();
        capture.reset();
        keep.reset();
        assert(!message.expired() && !callback.expired() && !handler.expired());
        if (pullAudio) {
            audio->pull();
            assert(message.expired() && !reply.expired());
        }
        if (pullUI) {
            ui->pull();
            assert(ui->remainingRequests() == 1 && reply.expired() && callback.expired());
        }
    }
    assert(delivered == (pullUI ? 3 : pullAudio ? 2 : 0));
    assert(message.expired() && reply.expired() && handler.expired() && callback.expired());
}

// Let the receiving thread recycle requests immediately. Use more than the
// original fixed queue capacity and fill all the reply slots before pulling.
void burst() {
    constexpr int count = 160;
    micromsg::NodeManager<Side> bus;
    bus.addCall<Get>(count);
    auto* ui = bus.createNode(Side::UI, {Side::Audio});
    auto* audio = bus.createNode(Side::Audio, {Side::UI});
    audio->on<Get>([](const Value& v, Value& out) { out = v; });
    bus.start();
    int replies = 0;
    for (int pass = 0; pass < 3; ++pass) {
        std::atomic<bool> done{false};
        std::thread receiver([&] {
            while (!done.load()) audio->pull();
            audio->pull();
        });
        for (int i = 0; i < count; ++i) {
            assert(ui->request<Get>(Side::Audio, std::make_shared<int>(i), [&, i](const Value& v) {
                assert(*v == i);
                ++replies;
            }));
        }
        done = true;
        receiver.join();
        assert(ui->remainingRequests() == 0);
        ui->pull();
        assert(ui->remainingRequests() == count && replies == count * (pass + 1));
    }
}

void reuseBuffers() {
    micromsg::Allocator pool;
    pool.reserveChunks(3, 3);
    pool.addType<Value>(2);
    pool.commit();
    auto first = pool.allocUnique<Value>();
    auto second = pool.allocUnique<Value>();
    *first.get() = std::make_shared<int>(4);
    std::weak_ptr<int> weak = *first.get();
    first = std::move(second);
    assert(weak.expired() && !second.get());
    auto last = std::move(first);
    assert(last.get() && !first.get());
    auto bytes = pool.allocArrayUnique<char>(3);
    assert(bytes.get() && bytes.count() == 3);
}
} // namespace

int main() {
    queuedLifetime(false, false); // removed before the first render
    queuedLifetime(true, false);  // reply still waiting for the editor
    queuedLifetime(true, true);
    burst();
    reuseBuffers();
    std::cout << "PASS: message ownership, shutdown and callback reuse\n";
}
