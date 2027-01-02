// SPDX-License-Identifier: GPL-2.0-or-later
// A medium that takes its time: a CD in a real drive, an image on a drive of
// the network. Everything of Windows runs on one thread of the host, so a
// read that waits for the drive stopped the whole of it, a tenth of a second
// and more at a time while an installer copied from a CD. Once a read took
// long, the next ones of that medium are made by a thread of their own, and
// only the program that reads waits (Volume::Backend::Begin).
#pragma once
#include "../src/volume.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
namespace HostSlowReads
{
using U = unsigned;
// NEO98_SLOW_CD=n: a CD gives n KB a second, for tools/test_slow_cd_host.py.
inline void Brake(U bytes)
{
    static const double rate = getenv("NEO98_SLOW_CD") ? atof(getenv("NEO98_SLOW_CD")) * 1024 : 0;
    if (rate > 0)
        std::this_thread::sleep_for(std::chrono::duration<double>(bytes / rate));
}
class Desk
{
  public:
    // Reads into the buffer and answers a Win32 error.
    using Job = std::function<U(void *out, U size, U &done)>;
    ~Desk() { Stop(); }
    // No read is under way when it returns; for the end of what a job uses.
    void Stop()
    {
        {
            std::lock_guard<std::mutex> hold(lock);
            stop = true;
            for (auto &item : items)
                item->Finish(1117);
            items.clear();
        }
        wake.notify_one();
        if (worker.joinable())
            worker.join();
    }
    // A read on the calling thread, with a look at the clock.
    template <class F> U Measure(F read)
    {
        const auto before = std::chrono::steady_clock::now();
        const U error = read();
        if (std::chrono::steady_clock::now() - before >= std::chrono::milliseconds(8))
            slow = true;
        return error;
    }
    bool Slow() const { return slow; }
    Volume::Reading *Begin(U size, Job job)
    {
        auto item = std::make_shared<Item>();
        item->job = std::move(job);
        item->bytes.resize(size);
        {
            std::lock_guard<std::mutex> hold(lock);
            if (stop)
                return nullptr;
            items.push_back(item);
            if (!worker.joinable())
                worker = std::thread([this] { Work(); });
        }
        wake.notify_one();
        return new Ticket(std::move(item));
    }

  private:
    struct Item
    {
        Job job;
        std::vector<unsigned char> bytes;
        U error = 0, done = 0;
        bool finished = false;
        std::atomic<bool> dropped{false}; // nobody waits for it any more
        std::mutex lock;
        std::condition_variable ready;
        void Finish(U result)
        {
            {
                std::lock_guard<std::mutex> hold(lock);
                error = result;
                finished = true;
            }
            ready.notify_all();
        }
    };
    struct Ticket final : Volume::Reading
    {
        explicit Ticket(std::shared_ptr<Item> made) : item(std::move(made)) {}
        ~Ticket() override { item->dropped = true; }
        bool Ready(U microseconds) override
        {
            std::unique_lock<std::mutex> hold(item->lock);
            return item->ready.wait_for(hold, std::chrono::microseconds(microseconds), [this] { return item->finished; });
        }
        U Result(void *out, U &done) override
        {
            std::lock_guard<std::mutex> hold(item->lock);
            done = 0;
            if (!item->finished)
                return 1117; // ERROR_IO_DEVICE
            if (!item->error)
                memcpy(out, item->bytes.data(), done = item->done);
            return item->error;
        }
        std::shared_ptr<Item> item;
    };
    void Work()
    {
        for (;;)
        {
            std::shared_ptr<Item> item;
            {
                std::unique_lock<std::mutex> hold(lock);
                wake.wait(hold, [this] { return stop || !items.empty(); });
                if (stop)
                    return;
                item = std::move(items.front());
                items.pop_front();
            }
            U done = 0;
            const U error = item->dropped ? 1117 : item->job(item->bytes.data(), U(item->bytes.size()), done);
            item->job = nullptr;
            item->done = done;
            item->Finish(error);
        }
    }
    std::atomic<bool> slow{false};
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::shared_ptr<Item>> items;
    bool stop = false;
    std::thread worker; // last: it uses everything above
};
} // namespace HostSlowReads
