#include "util/tc_timer.h"
#include "util/tc_common.h"
#include "util/tc_cron.h"
#include "util/tc_epoller.h"
#include <cmath>
#include <future>
#include <atomic>
#include <chrono>
#include "gtest/gtest.h"

#include <iostream>
#include <vector>

using namespace std;
using namespace tars;

class UtilTimerTest : public testing::Test
{
public:
	//添加日志
	static void SetUpTestCase()
	{
	}
	static void TearDownTestCase()
	{
	}
	virtual void SetUp()   //TEST跑之前会执行SetUp
	{
	}
	virtual void TearDown() //TEST跑完之后会执行TearDown
	{
	}
};

class TestClass
{
public:
    void test1()
    {
	    _data.push_back(std::make_pair(TNOWMS, 0));
    }

    void test2(int64_t i)
    {
	    _data.push_back(std::make_pair(TNOWMS, i));
    }

    void test3(int i)
    {
	    _data.push_back(std::make_pair(TNOWMS, i));
    }

    void testCron()
    {
	    _data.push_back(std::make_pair(TNOWMS, 0));
    }

    void testCron2()
    {
	    _data.push_back(std::make_pair(TNOWMS, 0));
    }

    vector<pair<int64_t, int64_t>> _data;
};


TEST_F(UtilTimerTest, testDelayTask1)
{
    TC_Timer timer;
    timer.startTimer(1);
    shared_ptr<TestClass> tPtr = std::make_shared<TestClass>();

    std::promise<void> completed;
    auto done = completed.get_future();
    timer.postDelayed(100, [tPtr, &completed]{ tPtr->test2(111); completed.set_value(); });
    auto status = done.wait_for(std::chrono::seconds(2));
    timer.stopTimer();
    ASSERT_EQ(std::future_status::ready, status);
    ASSERT_EQ(1u, tPtr->_data.size());
}

TEST_F(UtilTimerTest, testDelayTask2)
{
	TC_Timer timer;
	timer.startTimer(1);
	shared_ptr<TestClass> tPtr = std::make_shared<TestClass>();

	uint64_t id2 = timer.postDelayed(100, std::bind(&TestClass::test2, tPtr.get(), std::placeholders::_1), 111);
	TC_Common::msleep(5);

	timer.erase(id2);
	timer.stopTimer();
	ASSERT_TRUE(tPtr->_data.empty());
}

TEST_F(UtilTimerTest, testRepeatTask)
{
	using Clock = std::chrono::steady_clock;
	promise<int64_t> registration;
	auto id = registration.get_future();
	promise<void> cancelled;
	auto done = cancelled.get_future();
	vector<Clock::time_point> ticks;
	TC_Timer timer;
	timer.startTimer(1);
	const auto start = Clock::now();
	registration.set_value(timer.postRepeated(50, false, [&] {
		ticks.push_back(Clock::now());
		if (ticks.size() == 20)
		{
			// Cancel before the next tick can be queued on the worker.
			timer.erase(id.get());
			cancelled.set_value();
		}
	}));

	const auto status = done.wait_for(chrono::seconds(3));
	TC_Common::msleep(120);
	timer.stopTimer();

	ASSERT_EQ(future_status::ready, status);
	ASSERT_EQ(20u, ticks.size());
	// Check cumulative cadence so one delayed wakeup does not fail the test.
	const auto elapsed = chrono::duration_cast<chrono::milliseconds>(ticks.back() - start).count();
	EXPECT_GE(elapsed, 20 * 49);
#if TARGET_PLATFORM_WINDOWS
	// Each wait can round up by one Windows timer tick (about 16 ms).
	EXPECT_LE(elapsed, 20 * (50 + 16));
#else
	EXPECT_LE(elapsed, 20 * 56);
#endif
}

struct AAA
{
    AAA() {  };
    ~AAA() { };
    void test() {}
    atomic<int> xxx{100};
};

void fff(const std::shared_ptr<AAA>& ppp)
{
	ppp->xxx++;
//	cout << TC_Common::now2ms() << ", " << ppp->xxx << endl;
}

TEST_F(UtilTimerTest, testTimerMem)
{
    TC_Timer timer;
    timer.startTimer(1);

    std::shared_ptr<AAA> pa = std::make_shared<AAA>();

    //right
	{
		auto func = [pa]
		{
			fff(pa);
		};
		int xxx = pa->xxx;
		timer.postDelayed(100, func);
		TC_Common::msleep(120);
		ASSERT_TRUE(pa->xxx - xxx == 1);
	}

    //right
    {
        auto funcb = std::bind(fff, pa);
	    int xxx = pa->xxx;
        timer.postDelayed(100, funcb);
	    TC_Common::msleep(120);
	    ASSERT_TRUE(pa->xxx - xxx == 1);
    }

    //right
    {
	    int xxx = pa->xxx;
        timer.postDelayed(100, fff, pa);
	    TC_Common::msleep(120);
	    ASSERT_TRUE(pa->xxx - xxx == 1);
    }

    //right
    {
	    int xxx = pa->xxx;
        timer.postDelayed(100, std::bind(fff, std::ref(pa)));
	    TC_Common::msleep(120);
	    ASSERT_TRUE(pa->xxx - xxx == 1);
    }
    //wrong, unkown reason
//    if (1)
    {
	    int xxx = pa->xxx;
        timer.postDelayed(100, std::bind(fff, pa));
	    TC_Common::msleep(120);
	    ASSERT_TRUE(pa->xxx - xxx == 1);
    }

	timer.stopTimer();
}

TEST_F(UtilTimerTest, testTimerRepeatMem)
{
    TC_Timer timer;
    timer.startTimer(1);

    std::shared_ptr<AAA> pa = std::make_shared<AAA>();

    int xxx = pa->xxx;

    promise<int64_t> registration;
    auto id = registration.get_future();
    promise<void> reached;
    auto done = reached.get_future();
    registration.set_value(timer.postRepeated(50, false, [pa, xxx, &reached, &timer, &id] {
        fff(pa);
        if (pa->xxx - xxx == 20) {
            timer.erase(id.get());
            reached.set_value();
        }
    }));

    const auto status = done.wait_for(chrono::seconds(3));
    TC_Common::msleep(1000);
    timer.stopTimer();
    ASSERT_EQ(future_status::ready, status);
    EXPECT_EQ(20, pa->xxx - xxx);
    EXPECT_EQ(1, pa.use_count());
}

TEST_F(UtilTimerTest, testRepeatUseCount)
{
	TC_Timer timer;
	timer.startTimer(1);

	std::shared_ptr<AAA> pa = std::make_shared<AAA>();

	ASSERT_TRUE(pa.use_count() == 1);
	int64_t taskId = timer.postRepeated(50, false, std::bind(&AAA::test, pa));
	ASSERT_TRUE(pa.use_count() == 2);

	timer.erase(taskId);

	ASSERT_TRUE(pa.use_count() == 1);

	timer.postRepeated(50, false, std::bind(&AAA::test, pa));
	ASSERT_TRUE(pa.use_count() == 2);

	timer.clear();
	ASSERT_TRUE(pa.use_count() == 1);

	timer.stopTimer();
}

TEST_F(UtilTimerTest, testDelayCount)
{
    TC_Timer timer;
    timer.startTimer(1);

	timer.postDelayed(0, [] {
		TC_Common::msleep(100);
	});
	TC_Common::msleep(10);
	EXPECT_EQ(timer.waitCount(), 0);
	EXPECT_EQ(timer.runningCount(), 1);
	EXPECT_EQ(timer.count(), 1);

	timer.postDelayed(0, [] {
		TC_Common::msleep(100);
	});

	TC_Common::msleep(10);
	EXPECT_EQ(timer.waitCount(), 0);
	EXPECT_EQ(timer.runningCount(), 2);
	EXPECT_EQ(timer.count(), 2);

	TC_Common::msleep(50);
	cout << timer.count() << endl;

	timer.stopTimer();
}

namespace
{
class TimerProbe : public TC_Timer
{
public:
    int64_t deadline(uint64_t id) const
    {
        return int64_t(_mapEvent.at(id)->_fireMillseconds & ~STEADY_TAG);
    }

    set<uint64_t> due(uint64_t wall, int64_t steady)
    {
        EVENT_SET result;
        collectDueLocked(result, wall, steady);
        return result;
    }
};
}

TEST_F(UtilTimerTest, WallJumpDoesNotExpireRelativeTimers)
{
    TimerProbe timer; // Drive the two clocks explicitly without a worker thread.
    const uint64_t wall = TNOWMS;
    const uint64_t once = timer.postDelayed(1000, [] {});
    const uint64_t repeat = timer.postRepeated(2000, false, [] {});
    const uint64_t absolute = timer.postAtTime(wall + 5000, [] {});
    const uint64_t cron = timer.postCron("* * * * * *", [] {});
    const auto first = timer.deadline(once);
    const auto second = timer.deadline(repeat);
    EXPECT_EQ((set<uint64_t>{absolute, cron}), timer.due(wall + 3600000, first - 1));
    EXPECT_EQ((set<uint64_t>{once}), timer.due(wall - 3600000, first));
    EXPECT_TRUE(timer.due(wall - 3600000, second - 1).empty());
    EXPECT_EQ((set<uint64_t>{repeat}), timer.due(wall - 3600000, second));
}

TEST_F(UtilTimerTest, RollbackDoesNotBlockRelativeTasksBehindCalendarTasks)
{
    TimerProbe timer;
    const uint64_t wall = TNOWMS;
    const uint64_t absolute = timer.postAtTime(wall + 20, [] {});
    const uint64_t cancelled = timer.postDelayed(10, [] {});
    const uint64_t active = timer.postDelayed(100, [] {});
    timer.erase(cancelled);
    const auto deadline = timer.deadline(active);
    EXPECT_EQ((set<uint64_t>{active}), timer.due(wall - 7200000, deadline));
    EXPECT_EQ((set<uint64_t>{absolute}), timer.due(wall + 20, deadline + 1));
}
