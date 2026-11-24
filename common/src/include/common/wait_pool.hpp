#pragma once

#include <common/synchronisation.hpp>
#include <common/socket.hpp>

namespace lib {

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

#if !defined(_MSC_VER)
template <typename T>
void add_to_epoll(ndk::epoll &epoll, handle_type handle, uint32_t data) {
    if constexpr (std::is_same_v<T, socket>) {
        epoll.add(handle, EPOLLIN | EPOLLET, { .u32 = data });
    } else {
        epoll.add(handle, EPOLLIN, { .u32 = data });
    }
}
#endif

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

        add_to_epoll<T>(epoll, handle, index);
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
    std::array<handle_type, N> wait_objects;
#if defined(_MSC_VER)
    uint32_t count = 0; // Always max index + 1.
#else
    ndk::epoll epoll;
#endif
};

struct wait_handle {
    wait_handle(uint32_t value) : value{ value } {}
    uint32_t value;
};

template <uint32_t N>
#if defined(_MSC_VER)
    requires(N <= MAXIMUM_WAIT_OBJECTS)
#else
    requires(N <= std::numeric_limits<int32_t>::max())
#endif
struct dynamic_wait_pool {
    using handles_buffer = inplace_vector<handle_type, N>;

    std::pair<wait_handle, typename inplace_vector<handle_type, N>::iterator> get_wait_handle_and_handle_insert_iterator() {
        for (uint32_t i = 0; i < wait_handles.size(); ++i) {
            if (wait_handles[i].value != i) {
                assert(wait_handles[i].value > i);
                wait_handles.insert(wait_handles.begin() + i, i);
                return std::make_pair(wait_handle{ i }, handles.begin() + i);
            }
        }

        return std::make_pair(wait_handle{ wait_handles.size() }, handles.end());
    }

    template <typename T>
    wait_handle add(const T &wait_object) {
        auto [wait_handle, handle_insert_it] = get_wait_handle_and_handle_insert_iterator();
        handle_type handle = get_handle(wait_object);
        handles.insert(handle_insert_it, handle);

#if !defined(_MSC_VER)
        add_to_epoll<T>(epoll, handle, wait_handle.value);
#endif

        return wait_handle;
    }

    void remove(wait_handle wait_handle) {
        for (uint32_t i = 0; i < wait_handles.size(); ++i) {
            if (wait_handles[i].value == wait_handle.value) {
#if !defined(_MSC_VER)
                epoll.del(handles[i], true);
#endif

                wait_handles.erase(wait_handles.begin() + i);
                handles.erase(handles.begin() + i);
                return;
            }
        }

        throw std::runtime_error("Handle not found");
    }

    wait_handle wait() {
#if defined(_MSC_VER)
        DWORD wait_object_index = w32::wait_for_multiple_objects({ wait_handles.begin(), wait_handles.size() });
        return wait_handles[wait_object_index];
#else
        epoll_event event = epoll.wait();
        return event.data.u32;
#endif
    }
private:
    inplace_vector<handle_type, N> handles;
    inplace_vector<wait_handle, N> wait_handles;
#if !defined(_MSC_VER)
    ndk::epoll epoll;
#endif
};

}