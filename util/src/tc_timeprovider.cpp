/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License (the "License"); you may not use this file except 
 * in compliance with the License. You may obtain a copy of the License at
 *
 * https://opensource.org/licenses/BSD-3-Clause
 *
 * Unless required by applicable law or agreed to in writing, software distributed 
 * under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR 
 * CONDITIONS OF ANY KIND, either express or implied. See the License for the 
 * specific language governing permissions and limitations under the License.
 */

#include "util/tc_timeprovider.h"
#include "util/tc_logger.h"
#include <cmath>

namespace tars
{

TC_TimeProvider* TC_TimeProvider::g_tp = NULL;

TC_TimeProvider* TC_TimeProvider::getInstance()
{
    static std::once_flag flag;
    std::call_once(flag, []()
        { 
            g_tp = new TC_TimeProvider();
            g_tp->start();
        });

    return g_tp;
}

TC_TimeProvider::~TC_TimeProvider()
{
    terminate();
}

#if TARGET_PLATFORM_IOS || TARGET_PLATFORM_LINUX

//直接从寄存器获取开机上电以来的周期(和主频有关系)
//如果微处理器的主频是1MHZ的话，那么tsc就会在1秒内增加1000000
uint64_t TC_TimeProvider::GetCycleCount()
{
//__inline __attribute__((always_inline)) uint64_t rdtsc() {
#if defined(__i386__)
    int64_t ret;
    __asm__ volatile ("rdtsc" : "=A" (ret) );
    return ret;
#elif defined(__x86_64__) || defined(__amd64__)
    uint32_t lo, hi;
    __asm__ __volatile__("rdtsc" : "=a" (lo), "=d" (hi));
    return (((uint64_t)hi << 32) | lo);
#elif defined(__aarch64__)
uint64_t cntvct;
    asm volatile ("mrs %0, cntvct_el0" : "=r" (cntvct));
    return cntvct;
#else
#warning No high-precision counter available for your OS/arch
    return 0;
#endif
/*
    uint32_t high, low;
    __asm__ __volatile__("rdtsc" : "=a" (low), "=d" (high));

    uint64_t current_tsc    = ((uint64_t)high << 32) | low;
    return current_tsc;
*/
}

/*
 #define rdtsc(low,high) \
      __asm__ __volatile__("rdtsc" : "=a" (low), "=d" (high))
          uint64_t current_tsc    = ((uint64_t)high << 32) | low;
*/

#else
uint64_t TC_TimeProvider::GetCycleCount()
{
	LARGE_INTEGER tmp;
	QueryPerformanceCounter(&tmp);
	return tmp.QuadPart;
}

#endif

void TC_TimeProvider::getNow(timeval *tv)
{
#if TARGET_PLATFORM_IOS || TARGET_PLATFORM_LINUX
    if (_use_tsc.load(std::memory_order_relaxed))
    {
        for (int retry = 0; retry < 4; ++retry)
        {
            uint64_t s1 = _seq.load(std::memory_order_acquire);
            if (s1 == 0 || (s1 & 1u) != 0)
            {
                continue;
            }
            // A sequence check cannot make concurrent plain reads legal.
            timeval snap_tv;
            snap_tv.tv_sec = _snap_sec.load();
            snap_tv.tv_usec = _snap_usec.load();
            uint64_t snap_tsc = _snap_tsc;
            double snap_cycle = _snap_cpu_cycle;
            uint64_t s2 = _seq.load();
            if (s1 == s2)
            {
                if (snap_cycle > 0)
                {
                    *tv = snap_tv;
                    addTimeOffset(*tv, snap_tsc, snap_cycle);
                    return;
                }
                break;
            }
        }
    }
    TC_Common::gettimeofday(*tv);
#else
	TC_Common::gettimeofday(*tv);
#endif
}

uint64_t TC_TimeProvider::getNowMs()
{
    struct timeval tv;
    getNow(&tv);

    return tv.tv_sec * (int64_t)1000 + tv.tv_usec / 1000;
}

uint64_t TC_TimeProvider::getNowUs()
{
    struct timeval tv;
    getNow(&tv);

    return tv.tv_sec * (int64_t)1000000 + tv.tv_usec;
}

void TC_TimeProvider::run()
{
    memset(_tsc, 0x00, sizeof(_tsc));

    while (!_terminate)
    {
        int nextIdx = !_buf_idx;
        timeval& tt = _t[nextIdx];

        TC_Common::gettimeofday(tt);

        setTsc(tt);

        uint64_t s = _seq.load(std::memory_order_relaxed);
        _seq.store(s + 1);
        _snap_sec = tt.tv_sec;
        _snap_usec = tt.tv_usec;
        _snap_tsc = _tsc[nextIdx];
        _snap_cpu_cycle = _cpu_cycle;
        _seq.store(s + 2);
        _now_sec.store(tt.tv_sec, std::memory_order_relaxed);

        _buf_idx = nextIdx;

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void TC_TimeProvider::terminate()
{
    _terminate = true;

    if(joinable())
    {
        join();
    }
}
// double TC_TimeProvider::cpuMHz()
// {
//     if (_cpu_cycle != 0)
//         return 1.0 / _cpu_cycle;

//     return 0;
// }

void TC_TimeProvider::setTsc(timeval& tt)
{
    (void)tt;
    uint64_t current_tsc = GetCycleCount();
    uint64_t mono_us = (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    uint64_t& last_tsc   = _tsc[!_buf_idx];

    if (_last_mono_us == 0)
    {
        //第一次进来
        _cpu_cycle      = 0;
        last_tsc        = current_tsc;
        _last_mono_us   = mono_us;
        _last_cal_tsc   = current_tsc;
    }
    else
    {
        //使用单调时钟计算两次之间的间隔(us), 避免墙钟跳变污染 _cpu_cycle
        if (current_tsc > _last_cal_tsc && mono_us > _last_mono_us)
        {
            uint64_t sptime = mono_us - _last_mono_us;
            double sample = (double)sptime / (double)(current_tsc - _last_cal_tsc);
            if (_cpu_cycle <= 0)
            {
                _cpu_cycle = sample;
            }
            else if (sample > _cpu_cycle * 0.5 && sample < _cpu_cycle * 2.0)
            {
                _cpu_cycle = _cpu_cycle * 0.8 + sample * 0.2;
            }
        }

        last_tsc        = current_tsc;
        _last_mono_us   = mono_us;
        _last_cal_tsc   = current_tsc;
    }
}

void TC_TimeProvider::addTimeOffset(timeval& tt, const int &idx)
{
    addTimeOffset(tt, _tsc[idx], _cpu_cycle);
}

void TC_TimeProvider::addTimeOffset(timeval& tt, uint64_t base_tsc, double cpu_cycle)
{
    int64_t current_tsc = (int64_t)GetCycleCount();
    int64_t t = (int64_t)(current_tsc - (int64_t)base_tsc);

    //根据cpu的计数次数*周期时间得到时间间隔(us)
    int64_t offset = (int64_t)(t * cpu_cycle);
    //TSC 倒退超过阈值时回退到 gettimeofday
    if (t < -1000)
    {
        cerr<< "TC_TimeProvider add_time_offset error,correct it by use gettimeofday. offset:" << offset <<"|current_tsc:"<<current_tsc<<"|last_tsc:"<<base_tsc<<"|t:" << t <<endl;
        _use_tsc.store(false, std::memory_order_relaxed);
        TC_Common::gettimeofday(tt);
        return;
    }
    //偏差超过1s(例如进程/VM挂起恢复)时本次回退到 gettimeofday, 等待后台线程下次刷新
    if (offset > 1000000)
    {
        TC_Common::gettimeofday(tt);
        return;
    }
//	cout << "addTimeOffset:" << offset << ", " << cpu_cycle << ", t:" << t << endl;
    if (offset < 0)
    {
        offset = 0;
    }
    tt.tv_usec += offset;
    while (tt.tv_usec >= 1000000) { tt.tv_usec -= 1000000; tt.tv_sec++;}
}

}


