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

    timer.postDelayed(100, std::bind(&TestClass::test2, tPtr.get(), std::placeholders::_1), 111);
    TC_Common::msleep(106);
	ASSERT_TRUE(tPtr->_data.size() == 1);

    timer.stopTimer();
}

TEST_F(UtilTimerTest, testDelayTask2)
{
	TC_Timer timer;
	timer.startTimer(1);
	shared_ptr<TestClass> tPtr = std::make_shared<TestClass>();

	uint64_t id2 = timer.postDelayed(100, std::bind(&TestClass::test2, tPtr.get(), std::placeholders::_1), 111);
	TC_Common::msleep(5);

	ASSERT_TRUE(tPtr->_data.size() == 0);

	timer.erase(id2);

	timer.stopTimer();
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
