#include "util/tc_epoll_server.h"
#include "util/tc_epoller.h"
#include "util/tc_timeprovider.h"
#include "gtest/gtest.h"
#include "servant/Communicator.h"
#include "util/tc_logger.h"
#include "util/tc_thread.h"
#include <atomic>
#include <future>
#include <thread>
#include "util/tc_coroutine.h"
#include "util/tc_thread_pool.h"
#if TARGET_PLATFORM_LINUX
#include <dirent.h>
#endif

using namespace tars;

namespace
{
class RestartableWorker : public TC_Thread
{
public:
    std::atomic<int> calls{0};
    void run() override { ++calls; }
};

class CountingRoll : public TC_LoggerRoll
{
public:
    std::atomic<size_t> count{0};
    void roll(const std::deque<std::pair<size_t, std::string>> &items) override
    {
        count += items.size();
    }
};
}

TEST(TarsConcurrency, FinishedWorkerCanRestart)
{
    RestartableWorker worker;
    for (int i = 0; i < 100; ++i)
    {
        worker.start();
        while (worker.isAlive())
            std::this_thread::yield();
    }
    worker.join();
    EXPECT_EQ(100, worker.calls.load());
}

TEST(TarsConcurrency, LoggerRegistrationAndFlush)
{
    TC_LoggerThreadGroup group;
    group.start(1);
    TC_AutoPtr<CountingRoll> sink = new CountingRoll;
    std::thread writer([&] {
        for (int i = 0; i < 5000; ++i)
            sink->write({0, "test"});
    });
    for (int i = 0; i < 100; ++i)
    {
        sink->setupThread(&group);
        group.flush();
        sink->unSetupThread();
    }
    writer.join();
    group.terminate();
    EXPECT_FALSE(group.isStart());
    EXPECT_EQ(5000u, sink->count.load());
}

TEST(TarsConcurrency, ConcurrentProxyInitialization)
{
    Communicator comm;
    comm.setProperty("stat", "Test.Stat.Obj@tcp -h 127.0.0.1 -p 25998");
    auto create = [&] {
        return comm.stringToProxy<ServantPrx>("Test.Raft.Obj@tcp -h 127.0.0.1 -p 25999");
    };
    auto first = std::async(std::launch::async, create);
    auto second = std::async(std::launch::async, create);
    EXPECT_EQ(first.get().get(), second.get().get());
}

TEST(TarsConcurrency, TimeoutPolicyIsConsistent)
{
    Communicator comm;
    auto proxy = comm.stringToProxy<ServantPrx>("Test.Policy.Obj@tcp -h 127.0.0.1 -p 25999");
    auto writer = std::async(std::launch::async, [&] {
        CheckTimeoutInfo info;
        for (unsigned i = 1; i <= 5000; ++i)
        {
            info.checkTimeoutInterval = info.tryTimeInterval = i;
            proxy->tars_set_check_timeout(info);
        }
    });
    for (int i = 0; i < 5000; ++i)
    {
        auto info = proxy->tars_check_timeout_info();
        ASSERT_EQ(info.checkTimeoutInterval, info.tryTimeInterval);
    }
    writer.get();
    EXPECT_EQ(5000u, proxy->tars_check_timeout_info().tryTimeInterval);
}

TEST(TarsConcurrency, TimedOutCallbackDoesNotRunLater)
{
    TC_Epoller loop;
    loop.create(16);
    std::atomic<int> calls{0};
    loop.syncCallback([&]{ ++calls; }, 1);
    loop.done(10);
    EXPECT_EQ(0, calls.load());
    std::thread dispatch([&]{ loop.loop(10); });
    for (int i = 0; i < 30; ++i)
        loop.syncCallback([&]{ ++calls; }, 2000);
    loop.terminate();
    dispatch.join();
    EXPECT_EQ(30, calls.load());
}

TEST(TarsConcurrency, ConcurrentTimeSnapshots)
{
    TC_TimeProvider clock;
    clock.start();
    auto read = [&] {
        for (int i = 0; i < 100; ++i)
        {
            timeval tv;
            clock.getNow(&tv);
            if (tv.tv_usec < 0 || tv.tv_usec >= 1000000)
                return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    };
    auto other = std::async(std::launch::async, read);
    EXPECT_TRUE(read());
    EXPECT_TRUE(other.get());
}

TEST(TarsConcurrency, ManualListenDuringBind)
{
    TC_EpollServer::BindAdapter adapter(nullptr);
    EXPECT_FALSE(adapter.isManualListen());
    std::thread init([&] {
        for (int i = 0; i < 1000; ++i)
            adapter.enableManualListen();
    });
    for (int i = 0; i < 1000; ++i)
        (void)adapter.isManualListen();
    init.join();
    EXPECT_TRUE(adapter.isManualListen());
}

TEST(TarsConcurrency, ClosingAnotherReadyDescriptor)
{
    TC_Epoller loop;
    loop.create(16);
    std::unique_ptr<TC_Epoller::NotifyInfo> events[2];
    int calls = 0;
    for (int i = 0; i < 2; ++i)
    {
        events[i].reset(new TC_Epoller::NotifyInfo);
        events[i]->init(&loop);
        events[i]->getEpollInfo()->registerCallback({
            {EPOLLOUT, [&, i](const std::shared_ptr<TC_Epoller::EpollInfo> &) {
                ++calls;
                events[1 - i].reset();
                return false;
            }}
        }, EPOLLOUT);
    }
    loop.done(100);
    EXPECT_EQ(1, calls);
}

TEST(TarsConcurrency, SynchronousResponsePublishesPayload)
{
    Communicator comm;
    auto proxy = comm.stringToProxy<ServantPrx>("Test.Sync.Obj@tcp -h 127.0.0.1 -p 25999");
    for (int i = 0; i < 100; ++i)
    {
        ReqMessage message;
        message.proxy = proxy.get();
        ReqMonitor monitor(&message);
        std::thread responder([&] {
            message.data._szHost = "completed";
            monitor.notify();
        });
        if (i % 2)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        EXPECT_TRUE(monitor.wait());
        EXPECT_EQ("completed", message.data._szHost);
        responder.join();
    }
}

TEST(TarsConcurrency, CompletionIncludesDequeuedTask)
{
    TC_ThreadPool pool;
    pool.init(2);
    pool.start();
    for (int i = 0; i < 3000; ++i)
    {
        auto result = pool.exec([i]{ return i; });
        ASSERT_TRUE(pool.waitForAllDone(3000));
        ASSERT_EQ(std::future_status::ready, result.wait_for(std::chrono::milliseconds(0)));
        EXPECT_EQ(i, result.get());
    }
    pool.stop();
}

TEST(TarsConcurrency, ControlBelongsToOriginalStart)
{
    class Worker : public TC_Thread
    {
    public:
        std::atomic<bool> hold{false};
        void run() override { while (hold) std::this_thread::yield(); }
    } worker;
    auto old = worker.start();
    old.join();
    worker.hold = true;
    auto current = worker.start();
    EXPECT_EQ(std::thread::id(), old.id());
    EXPECT_NE(old.id(), current.id());
    std::thread waiter([current]() mutable { current.join(); });
    worker.hold = false;
    worker.join();
    waiter.join();
    EXPECT_FALSE(worker.joinable());
}

TEST(TarsConcurrency, CallbackTimeoutDoesNotWaitForCallerLock)
{
    TC_Epoller loop;
    loop.create(16);
    std::mutex caller;
    std::promise<bool> acquired;
    auto result = acquired.get_future();
    std::thread dispatcher([&]{ loop.loop(10); });
    {
        std::lock_guard<std::mutex> lock(caller);
        loop.syncCallback([&]{
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            bool ok = false;
            while (!(ok = caller.try_lock()) && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (ok) caller.unlock();
            acquired.set_value(ok);
        }, 200);
    }
    auto status = result.wait_for(std::chrono::seconds(3));
    loop.terminate();
    dispatcher.join();
    ASSERT_EQ(std::future_status::ready, status);
    EXPECT_TRUE(result.get());
}

TEST(TarsConcurrency, ShutdownCancelsPendingNotification)
{
    TC_Epoller loop;
    loop.create(16);
    std::atomic<int> calls{0};
    auto waiting = std::async(std::launch::async, [&] { loop.syncCallback([&]{ ++calls; }); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    loop.terminate();
    EXPECT_EQ(std::future_status::ready, waiting.wait_for(std::chrono::seconds(2)));
    EXPECT_EQ(0, calls.load());
}

#if TARGET_PLATFORM_LINUX
TEST(TarsConcurrency, UnservicedCallbacksReleaseDescriptors)
{
    auto count = [] {
        int n = 0;
        DIR *dir = opendir("/proc/self/fd");
        if (!dir) return -1;
        while (readdir(dir)) ++n;
        closedir(dir);
        return n;
    };
    const int before = count();
    ASSERT_GT(before, 0);
    {
        TC_Epoller loop;
        loop.create(16);
        for (int i = 0; i < 20; ++i)
            loop.syncCallback([]{}, 1);
    }
    EXPECT_EQ(before, count());
}
#endif

TEST(TarsConcurrency, ConcurrentCommunicatorShutdown)
{
    Communicator comm;
    comm.stringToProxy<ServantPrx>("Test.Stop.Obj@tcp -h 127.0.0.1 -p 25999");
    std::thread observer([&]{ while (!comm.isTerminating()) std::this_thread::yield(); });
    std::thread second([&]{ comm.terminate(); });
    comm.terminate();
    observer.join();
    second.join();
    EXPECT_TRUE(comm.isTerminating());
}

TEST(TarsConcurrency, SchedulerRegistrationDuringEnumeration)
{
    struct TestComm : Communicator
    {
        using Communicator::createSchedCommunicatorEpoll;
        using Communicator::eraseSchedCommunicatorEpoll;
        using Communicator::initialize;
    } comm;
    comm.initialize();
    const auto size = comm.getAllCommunicatorEpoll().size();
    std::atomic<bool> stop{false};
    std::thread reader([&] {
        while (!stop)
        {
            const auto snapshot = comm.getAllCommunicatorEpoll();
            EXPECT_GE(snapshot.size(), size);
            EXPECT_LE(snapshot.size(), size + 1);
        }
    });
    TC_CoroutineScheduler::create();
    for (int i = 0; i < 30; ++i)
    {
        comm.createSchedCommunicatorEpoll(0, std::make_shared<ReqInfoQueue>(16));
        comm.eraseSchedCommunicatorEpoll(0);
    }
    stop = true;
    reader.join();
    TC_CoroutineScheduler::reset();
    EXPECT_EQ(size, comm.getAllCommunicatorEpoll().size());
}

TEST(TarsConcurrency, LazyWakeupWhileAddingTimer)
{
    TC_Epoller loop;
    loop.create(16, false);
    std::atomic<bool> ran{false};
    std::thread producer([&] { loop.asyncCallback([&] { ran = true; }); });
    // onAddTimer also reads the wakeup handle while the first callback creates it.
    loop.postDelayed(1000, [] {});
    producer.join();
    loop.done(100);
    EXPECT_TRUE(ran.load());
}
