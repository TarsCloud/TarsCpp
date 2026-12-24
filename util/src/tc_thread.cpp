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

#include "util/tc_thread.h"
#include "util/tc_port.h"
#include "util/tc_coroutine.h"
#include "util/tc_common.h"
#include <sstream>
#include <cerrno>
#include <cassert>

namespace tars
{


// Each start publishes a distinct handle. Copies of a control retain their
// original generation, including its synchronization for join and detach.
struct TC_ThreadControl::Handle
{
    explicit Handle(std::thread *external = nullptr) : thread(external ? external : &owned) {}
    ~Handle() { if (owned.joinable()) owned.detach(); }
    std::thread owned;
    std::thread *thread;
    std::mutex mutex;
    std::condition_variable done;
    bool joining = false;
    std::thread::id joiningId;
};

TC_ThreadControl::TC_ThreadControl(std::thread *th) : _handle(std::make_shared<Handle>(th))
{
    assert(th);
}

void TC_ThreadControl::join()
{
    auto h = _handle;
    if (!h) return;
    std::unique_lock<std::mutex> lock(h->mutex);
    if (std::this_thread::get_id() == (h->joining ? h->joiningId : h->thread->get_id()))
        throw TC_ThreadThreadControl_Exception("[TC_ThreadControl::join] cannot join self");
    h->done.wait(lock, [&]{ return !h->joining; });
    if (!h->thread->joinable()) return;
    h->joiningId = h->thread->get_id();
    h->joining = true;
    // Worker callbacks may themselves query id(). Never join under this mutex.
    lock.unlock();
    try { h->thread->join(); }
    catch (...)
    {
        lock.lock();
        h->joining = false;
        h->done.notify_all();
        throw;
    }
    lock.lock();
    h->joining = false;
    h->done.notify_all();
}

void TC_ThreadControl::detach()
{
    if (!_handle) return;
    std::lock_guard<std::mutex> lock(_handle->mutex);
    if (!_handle->joining && _handle->thread->joinable())
        _handle->thread->detach();
}

std::thread::id TC_ThreadControl::id() const
{
    if (!_handle) return std::thread::id();
    std::lock_guard<std::mutex> lock(_handle->mutex);
    return _handle->joining ? _handle->joiningId : _handle->thread->get_id();
}

void TC_ThreadControl::sleep(int64_t millsecond)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(millsecond));
}

void TC_ThreadControl::yield()
{
    std::this_thread::yield();
}

TC_Thread::TC_Thread(const string &threadName) : _threadName(threadName), _running(false)
{
}

TC_Thread::~TC_Thread() = default;

void TC_Thread::setThreadName(const string &threadName)
{
	_threadName = threadName;
}

class RunningClosure
{
public:
	RunningClosure(TC_Thread *pThread): _pThread(pThread) {
		pThread->_running = true;
	}

	~RunningClosure() {
		if(!_pThread->getScheduler())
		{
			//非协程模式
			_pThread->_running = false;
		}
	}
protected:

	TC_Thread *_pThread;
};

void TC_Thread::threadEntry(TC_Thread *pThread)
{
	RunningClosure r(pThread);

    {
        TC_ThreadLock::Lock sync(pThread->_lock);
        pThread->_lock.notifyAll();
    }

    try
    {
        pThread->run();
    }
    catch (exception &ex)
    {
        cerr << std::this_thread::get_id() << "|" << ex.what() << endl;
        throw;
    }
    catch (...)
    {
        throw;
    }
}

TC_ThreadControl TC_Thread::start()
{
    TC_ThreadLock::Lock sync(_lock);

    if (_running || _starting)
    {
        throw TC_ThreadThreadControl_Exception("[TC_Thread::start] thread has start");
    }

    // A finished worker can be restarted. Reap its native handle before
    // replacing it, including the case where the caller already joined it.
    join();
    auto handle = std::make_shared<TC_ThreadControl::Handle>();
    _starting = true;
    _running = true;
    try
    {
        handle->owned = std::thread(&TC_Thread::threadEntry, this);
    }
    catch(exception &ex)
    {
        _starting = false;
        _running = false;
        throw TC_ThreadThreadControl_Exception("[TC_Thread::start] thread start error:" + string(ex.what()));
    }

    std::atomic_store(&_handle, handle);
    _lock.wait();
    _starting = false;
    return TC_ThreadControl(handle);
}

void TC_Thread::coroutineEntry(TC_Thread *pThread, uint32_t iPoolSize, size_t iStackSize, bool autoQuit)
{
	pThread->_scheduler = TC_CoroutineScheduler::create();

	pThread->_scheduler->setPoolStackSize(iPoolSize, iStackSize);

    if(autoQuit)
    {
	    pThread->_scheduler->setNoCoroutineCallback([](TC_CoroutineScheduler *scheduler){
            scheduler->terminate();
        });
    }

	pThread->_scheduler->go(std::bind(TC_Thread::threadEntry, pThread));

    {
        TC_ThreadLock::Lock sync(pThread->_lock);
        pThread->_lock.notifyAll();
    }

	pThread->_scheduler->run();

    pThread->_scheduler.reset();
    TC_CoroutineScheduler::reset();
    pThread->_running = false;
}

TC_ThreadControl TC_Thread::startCoroutine(uint32_t iPoolSize, size_t iStackSize, bool autoQuit)
{
    TC_ThreadLock::Lock sync(_lock);

    if (_running || _starting)
    {
        throw TC_ThreadThreadControl_Exception("[TC_Thread::startCoroutine] thread has start");
    }

    // A finished worker can be restarted. Reap its native handle before
    // replacing it, including the case where the caller already joined it.
    join();
    auto handle = std::make_shared<TC_ThreadControl::Handle>();
    _starting = true;
    _running = true;
    try
    {
        handle->owned = std::thread(&TC_Thread::coroutineEntry, this, iPoolSize, iStackSize, autoQuit);
    }
    catch(exception &ex)
    {
        _starting = false;
        _running = false;
        throw TC_ThreadThreadControl_Exception("[TC_Thread::startCoroutine] thread start error:" + string(ex.what()));
    }

    std::atomic_store(&_handle, handle);
    _lock.wait();
    _starting = false;
    return TC_ThreadControl(handle);
    
}

void TC_Thread::join()
{
    getThreadControl().join();
}

bool TC_Thread::joinable()
{
    return getThreadControl().id() != std::thread::id();
}

void TC_Thread::detach()
{
    getThreadControl().detach();
}

std::thread* TC_Thread::getThread()
{
    auto h = std::atomic_load(&_handle);
    return h ? h->thread : nullptr;
}

TC_ThreadControl TC_Thread::getThreadControl()
{
    return TC_ThreadControl(std::atomic_load(&_handle));
}

bool TC_Thread::isAlive() const
{
    return _running;
}

uint64_t TC_Thread::CURRENT_THREADID()
{
    static thread_local uint64_t threadId = 0;
    if(threadId == 0 )
    {
        std::stringstream ss;
        ss << std::this_thread::get_id();
        threadId = std::strtoll(ss.str().c_str(), NULL, 0);
    }
    return threadId;
}

}

