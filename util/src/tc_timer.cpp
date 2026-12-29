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

#include "util/tc_timer.h"
#include "util/tc_logger.h"

namespace tars
{

constexpr uint64_t TC_TimerBase::STEADY_TAG;

TC_TimerBase::~TC_TimerBase()
{
}

void TC_TimerBase::clear()
{
	std::lock_guard<std::mutex> lock(_mutex);

	_mapEvent.clear();
	_mapTimer.clear();
	_repeatIds.clear();
	_nextTimer = -1;
}

size_t TC_TimerBase::count()
{
	std::lock_guard<std::mutex> lock(_mutex);

	return _mapEvent.size() + _tmpEvent.size();
}

size_t TC_TimerBase::waitCount()
{
	std::lock_guard<std::mutex> lock(_mutex);

	return _mapEvent.size();
}

size_t TC_TimerBase::runningCount()
{
	std::lock_guard<std::mutex> lock(_mutex);

	return _tmpEvent.size();
}

size_t TC_TimerBase::repeatCount()
{
	std::lock_guard<std::mutex> lock(_mutex);

	return _repeatIds.size();
}

uint32_t TC_TimerBase::genUniqueId()
{
	uint32_t i = ++_increaseId;
	if (i == 0)
	{
		i = ++_increaseId;
	}

	return i;
}


bool TC_TimerBase::exist(int64_t uniqId,bool repeat )
{
	std::lock_guard<std::mutex> lock(_mutex);
	if (repeat)
	{
		return  _repeatIds.find(uniqId) != _repeatIds.end();
	}
	else
	{
		return _mapEvent.find(uniqId) != _mapEvent.end();
	}
}

void TC_TimerBase::erase(int64_t uniqId)
{
	std::lock_guard<std::mutex> lock(_mutex);
	auto it = _mapEvent.find(uniqId);

	//LOG_CONSOLE_DEBUG << "before erase event!" << ",uniqId=" << uniqId << "|event size :" << _mapEvent.size() << "|timer size:" << _mapTimer.size() << endl;
	if (it != _mapEvent.end())
	{
		auto itEvent = _mapTimer.find(it->second->_fireMillseconds);
		if (itEvent != _mapTimer.end())
		{
			itEvent->second.erase(uniqId);
			if (itEvent->second.empty())
			{
				_mapTimer.erase(itEvent);
			}
		}
		it->second->_func = nullptr;
		_mapEvent.erase(it);
	}
	_repeatIds.erase(uniqId);
}

int64_t TC_TimerBase::post(const shared_ptr<TC_TimerBase::Func> & event, bool repeat)
{
	std::unique_lock <std::mutex> lock(_mutex);

	int64_t uniqId = event->_uniqueId;
	if (repeat) {
		_repeatIds.insert(uniqId);
	}

	if(_mapEvent.find(uniqId) == _mapEvent.end()) {
		_mapEvent[uniqId] = event;
	}

    const auto key = event->_fireMillseconds;
    auto head = key >= STEADY_TAG ? _mapTimer.lower_bound(STEADY_TAG) : _mapTimer.begin();
    const bool wake = head == _mapTimer.end() || key < head->first;
    _mapTimer[key].insert(uniqId);
    if (wake)
    {
        _nextTimer = nextTimerLocked();
        onAddTimer();
    }

	return uniqId;
}

int64_t TC_TimerBase::fireEvents(int64_t ms)
{
	//get timer event
	EVENT_SET el;

	//获得事件, 返回下一次时间
	getEvents(el);

	auto itList = el.begin();

	while (itList != el.end())
	{
		shared_ptr<Func> func ;

		MAP_EVENT::iterator it; 
		{
			std::lock_guard<std::mutex> lock(_mutex);

			it = _mapEvent.find(*itList);

			if (it != _mapEvent.end()) {

				func = it->second;

				_tmpEvent[it->first] = it->second;

				_mapEvent.erase(it);
			}
		}

		if(func) {
			//执行具体事件对象
			onFireEvent(func->_func);
		}

		++itList;
	}

	std::lock_guard <std::mutex> lock(_mutex);

    return waitTimeLocked(ms);
}

int64_t TC_TimerBase::waitTimeLocked(int64_t fallback) const
{
    if (_mapTimer.empty())
        return fallback;

    auto first = _mapTimer.begin();
    int64_t wait = INT64_MAX;
    if (first->first < STEADY_TAG)
    {
        wait = int64_t(first->first) - int64_t(TNOWMS);
        // A wall-clock step cannot wake wait_for or epoll_wait by itself.
        wait = (std::min)(wait, int64_t(1000));
        first = _mapTimer.lower_bound(STEADY_TAG);
    }
    if (first != _mapTimer.end())
        wait = (std::min)(wait, int64_t(first->first - STEADY_TAG) - steadyMs());

    // epoll_wait accepts a signed int. Also avoid overflowing wait_for on long delays.
    return (std::min)(int64_t(INT32_MAX), (std::max)(int64_t(0), wait));
}

int64_t TC_TimerBase::nextTimerLocked() const
{
    if (_mapTimer.empty())
        return -1;
    auto first = _mapTimer.begin();
    int64_t next = INT64_MAX;
    if (first->first < STEADY_TAG)
    {
        next = int64_t(first->first);
        first = _mapTimer.lower_bound(STEADY_TAG);
    }
    if (first != _mapTimer.end())
    {
        const int64_t now = TNOWMS;
        const auto remaining = int64_t(first->first - STEADY_TAG) - steadyMs();
        next = (std::min)(next, now + (std::min)(remaining, INT64_MAX - now));
    }
    return next;
}

int64_t TC_TimerBase::nextTimer() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return nextTimerLocked();
}

void TC_TimerBase::collectDueLocked(EVENT_SET &events, uint64_t wall, int64_t steady)
{
    auto it = _mapTimer.begin();
    while (it != _mapTimer.end() && it->first <= wall && it->first < STEADY_TAG)
    {
        events.insert(it->second.begin(), it->second.end());
        it = _mapTimer.erase(it);
    }
    if (it != _mapTimer.end() && it->first < STEADY_TAG)
        it = _mapTimer.lower_bound(STEADY_TAG);
    while (it != _mapTimer.end() && it->first <= (STEADY_TAG | uint64_t(steady)))
    {
        events.insert(it->second.begin(), it->second.end());
        it = _mapTimer.erase(it);
    }
}

int64_t TC_TimerBase::getEvents(TC_TimerBase::EVENT_SET &el)
{
    std::lock_guard<std::mutex> lock(_mutex);
    collectDueLocked(el, TNOWMS, steadyMs());
    _nextTimer = nextTimerLocked();
    return _nextTimer;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
TC_Timer::~TC_Timer()
{
	stopTimer();
}

void TC_Timer::startTimer(int numThread)
{
	if (numThread <= 0)
	{
		numThread = 1;
	}

	_terminate = false;

	//多个线程, 其中一个给TC_Timer::run使用
	_tpool.init(numThread + 1);
	_tpool.start();
	_tpool.exec(std::bind(&TC_Timer::run, this));
}

void TC_Timer::stopTimer()
{
	if (_terminate)
	{
		return;
	}

    clear();
	{
		std::unique_lock<std::mutex> lck(_mutex);
		_terminate = true;
		_cond.notify_all();
	}

	_tpool.stop();
}

void TC_Timer::onAddTimer()
{
	_cond.notify_one();
}

void TC_Timer::onFireEvent(std::function<void()> func)
{
	//执行具体事件对象
	_tpool.exec(func);
}


tuple<int64_t, int64_t, int64_t> TC_Timer::status()
{
	std::unique_lock<std::mutex> lock(_mutex);
	return make_tuple(_tpool.getJobNum(), _mapEvent.size(), _repeatIds.size());
}

void TC_Timer::run()
{
	while (!_terminate)
	{
		try
		{
			fireEvents(1000);

			std::unique_lock <std::mutex> lock(_mutex);

            if (_terminate)
                break;
            const auto ms = waitTimeLocked(1000);
            _cond.wait_for(lock, std::chrono::milliseconds(ms));
		}
		catch (exception & ex) {
			cerr << ex.what() << endl;
		}
	}
}

}


