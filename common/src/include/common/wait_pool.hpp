#pragma once

#include <common/synchronisation.hpp>
#include <common/socket.hpp>

namespace lib {

template <uint32_t N>
    requires(N <= std::numeric_limits<int32_t>::max())
struct wait_pool {
#if !defined(_MSC_VER)
    wait_pool() {
        std::ranges::fill(wait_objects, handle{});
    }
#endif

    template <typename T>
    void add(uint32_t index, const T &wait_object) {
        handle_type handle = get_handle(wait_object);
#if defined(_MSC_VER)
        count = std::max(index + 1, count);
#else
        if (wait_objects[index] != lib::handle{}) {
            epoll.del(wait_objects[index], true);
            wait_objects[index] = lib::handle{};
        }

        if constexpr (std::is_same_v<T, socket>) {
            epoll.add(handle, EPOLLIN | EPOLLET, { .u32 = index });
        } else {
            epoll.add(handle, EPOLLIN, { .u32 = index });
        }
#endif
        wait_objects[index] = handle;
    }

    uint32_t wait() {
#if defined(_MSC_VER)
        DWORD wait_result = w32::wait_for_multiple_objects({ wait_objects.begin(), count });
        return static_cast<uint32_t>(wait_result);
#else
        epoll_event event = epoll.wait();
        return event.data.u32;
#endif
    }
private:
    template <typename T>
    handle_type get_handle(const T &wait_object) {
        if constexpr (std::is_same_v<T, handle_type>) {
            return wait_object; // TODO: This isn't ideal because on Linux, sockets need EPOLLET.
        } else if constexpr (std::is_same_v<T, socket>) {
            return wait_object.synchronisation_handle();
        } else if constexpr (std::is_same_v<T, jthread>) {
            return wait_object.stop_token();
        } else if constexpr ((std::is_same_v<T, event>) || (std::is_same_v<T, repeater> || std::is_same_v<T, timer>)) {
            return wait_object.base();
        } else {
            static_assert(false, "Unsupported type");
        }
    }

    std::array<handle_type, N> wait_objects;
#if defined(_MSC_VER)
    uint32_t count = 0; // Always max index + 1.
#else
    ndk::epoll epoll;
#endif
};

}