#pragma once

#if defined(__MINGW32__)
#include "util/tc_platform.h"
#include <memory>
#include <stdexcept>
#include <windows.h>
#endif

namespace tars
{
namespace detail
{

#if defined(__MINGW32__)
// winpthreads can release GCC's emulated TLS before the C++ destructors run.
// Keep the object and its cleanup callback in the same native FLS slot.
template<class T>
void NTAPI deleteThreadValue(void *value)
{
    delete static_cast<T *>(value);
}
#endif

// A tag separates independent caches of the same type.
template<class T, class Tag = void>
T &threadValue()
{
#if defined(__MINGW32__)
    static const DWORD slot = FlsAlloc(&deleteThreadValue<T>);
    if (slot == FLS_OUT_OF_INDEXES)
        throw std::runtime_error("FlsAlloc failed");

    auto *value = static_cast<T *>(FlsGetValue(slot));
    if (!value)
    {
        std::unique_ptr<T> fresh(new T());
        if (!FlsSetValue(slot, fresh.get()))
            throw std::runtime_error("FlsSetValue failed");
        value = fresh.release();
    }
    return *value;
#else
    static thread_local T value;
    return value;
#endif
}

}
}
