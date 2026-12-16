#pragma once

#include <atomic>
#include "util/tc_thread_storage.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace tars
{

namespace detail
{

inline uint64_t currentTlsPoolTid()
{
    static std::atomic<uint64_t> g_nextTid{1};
    thread_local const uint64_t tl_tid = g_nextTid.fetch_add(1, std::memory_order_relaxed);
    return tl_tid;
}

template<size_t BlockSize>
struct TlsSlabFreelist
{
    static constexpr size_t MAX_CACHED = 256;

    std::vector<void*> blocks;
    bool alive = true;

    TlsSlabFreelist()
    {
        blocks.reserve(64);
    }

    ~TlsSlabFreelist()
    {
        alive = false;
        for (void* p : blocks)
        {
            ::operator delete(p);
        }
        blocks.clear();
    }

    static TlsSlabFreelist& instance()
    {
        return threadValue<TlsSlabFreelist>();
    }
};

struct alignas(16) TlsPoolBlockHeader
{
    uint64_t ownerTid;
    size_t elemSize;
};

} // namespace detail

template<typename T>
class TlsPoolAllocator
{
public:
    using value_type = T;

    TlsPoolAllocator() noexcept = default;

    template<typename U>
    TlsPoolAllocator(const TlsPoolAllocator<U>&) noexcept {}

    T* allocate(size_t n)
    {
        constexpr size_t kHeader = sizeof(detail::TlsPoolBlockHeader);
        const size_t bytes = n * sizeof(T);
        if (n == 1)
        {
            auto& list = detail::TlsSlabFreelist<sizeof(T)>::instance();
            if (list.alive && !list.blocks.empty())
            {
                void* raw = list.blocks.back();
                list.blocks.pop_back();
                return reinterpret_cast<T*>(static_cast<char*>(raw) + kHeader);
            }
        }
        void* raw = ::operator new(kHeader + bytes);
        auto* hdr = static_cast<detail::TlsPoolBlockHeader*>(raw);
        hdr->ownerTid = detail::currentTlsPoolTid();
        hdr->elemSize = sizeof(T);
        return reinterpret_cast<T*>(static_cast<char*>(raw) + kHeader);
    }

    void deallocate(T* p, size_t n) noexcept
    {
        if (!p) return;
        constexpr size_t kHeader = sizeof(detail::TlsPoolBlockHeader);
        void* raw = reinterpret_cast<char*>(p) - kHeader;
        auto* hdr = static_cast<detail::TlsPoolBlockHeader*>(raw);
        if (n == 1 && hdr->elemSize == sizeof(T) && hdr->ownerTid == detail::currentTlsPoolTid())
        {
            auto& list = detail::TlsSlabFreelist<sizeof(T)>::instance();
            if (list.alive && list.blocks.size() < detail::TlsSlabFreelist<sizeof(T)>::MAX_CACHED)
            {
                list.blocks.push_back(raw);
                return;
            }
        }
        ::operator delete(raw);
    }

    template<typename U>
    bool operator==(const TlsPoolAllocator<U>&) const noexcept { return true; }

    template<typename U>
    bool operator!=(const TlsPoolAllocator<U>&) const noexcept { return false; }
};

template<typename T, typename... Args>
inline std::shared_ptr<T> makePooledShared(Args&&... args)
{
    return std::allocate_shared<T>(TlsPoolAllocator<T>{}, std::forward<Args>(args)...);
}

} // namespace tars
