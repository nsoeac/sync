#pragma once

#include <common/synchronisation.hpp>
#include <common/socket.hpp>
#include <common/thread.hpp>
#include <common/container.hpp>
#include <common/log/log.hpp>

namespace lib {

namespace detail {

#if defined(_MSC_VER)
inline constexpr char WAIT_POOL_MODULE_NAME[] = "Wait Pool";
inline constexpr char DYNAMIC_WAIT_POOL_MODULE_NAME[] = "Dynamic Wait Pool";
#else
inline constexpr char WAIT_POOL_MODULE_NAME[] = "sync.wait_pool";
inline constexpr char DYNAMIC_WAIT_POOL_MODULE_NAME[] = "sync.dynamic_wait_pool";
#endif

inline constexpr Log_Level WAIT_POOL_LOG_LEVEL = Log_Level::Verbose;

}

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

template <typename T>
std::string stringify_wait_object(const T &wait_object) {
    if constexpr (std::is_same_v<T, handle_type>) {
        return std::format("{}", wait_object);
    } else if constexpr (std::is_same_v<T, socket>) {
        return std::format("{{ socket: {} }}", wait_object.synchronisation_handle());
    } else if constexpr (std::is_same_v<T, jthread>) {
        return std::format("{{ jthread: {} }}", wait_object.stop_token());
    } else if constexpr (std::is_same_v<T, event>) {
        return std::format("{{ event: {} }}", wait_object.base());
    } else if constexpr (std::is_same_v<T, repeater>) {
        return std::format("{{ repeater: {} }}", wait_object.base());
    } else if constexpr (std::is_same_v<T, timer>) {
        return std::format("{{ timer: {} }}", wait_object.base());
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
struct wait_pool : Module_Logger<detail::WAIT_POOL_MODULE_NAME, detail::WAIT_POOL_LOG_LEVEL> {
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

inline constexpr size_t DYNAMIC_WAIT_POOL_LIMIT = 64; // The limit on Windows.

struct wait_handle {
    wait_handle(uint8_t value) : value{ value } {}

    bool operator<(const wait_handle &other) const {
        return value < other.value;
    }

    uint8_t value; // Since we can only store 64.
};

struct dynamic_wait_pool : Module_Logger<detail::DYNAMIC_WAIT_POOL_MODULE_NAME, detail::WAIT_POOL_LOG_LEVEL> {
    template <typename T>
    wait_handle add(const T &wait_object) {
        auto [wait_handle, handle_insert_it] = get_wait_handle_and_handle_insert_iterator();
        handle_type handle = get_handle(wait_object);

        if constexpr (DEBUG) {
            if (std::ranges::find(handles, handle) != handles.end()) {
                print_error("Attempted to insert handle {} for {} into wait pool but it's already there; pool is", wait_handle.value, stringify_wait_object(wait_object));
                print_pool();
                throw std::runtime_error("Duplicate handle in wait pool");
            }
        }

        add_inner<T>(handle, wait_handle);
        handles.insert(handle_insert_it, handle);

        if constexpr (DEBUG) {
            size_t index = std::distance(handles.begin(), handle_insert_it);
            print_debug("Inserted handle {} into wait pool at index {}; pool is now", stringify_wait_object(wait_object), index);
            print_pool();
        }

        return wait_handle;
    }

    void remove(wait_handle wait_handle) {
        for (uint8_t i = 0; i < static_cast<uint8_t>(wait_handles.size()); ++i) {
            if (wait_handles[i].value == wait_handle.value) {
                print_warn("Removing wait handle {} from wait pool at index {}", wait_handle.value, i);
                remove_inner(i);
                wait_handles.erase(wait_handles.begin() + i);
                handles.erase(handles.begin() + i);
                print_warn("Pool is now");
                print_pool();
                return;
            }
        }

        throw std::runtime_error("Handle not found");
    }

#if defined(_MSC_VER)
    [[nodiscard]] wait_handle wait() {
        DWORD wait_object_index = w32::wait_for_multiple_objects({ handles.begin(), handles.size() });

        if constexpr (DEBUG) {
            print_info("Wait triggered: wait object index is {} which corresponds to wait handle {}", wait_object_index, wait_handles[wait_object_index].value);
        }

        return wait_handles[wait_object_index];
    }
#else
    [[nodiscard]] wait_handle wait() {
        epoll_event event = epoll.wait();
        return wait_handle{ static_cast<uint8_t>(event.data.u32) };
    }
#endif
private:
    void print_pool() {
        for (size_t i = 0; i < handles.size(); i++) {
            print_debug("Index {}: {}", i, handles[i], wait_handles[i].value);
        }
    }

    [[nodiscard]] std::pair<wait_handle, typename inplace_vector<handle_type, DYNAMIC_WAIT_POOL_LIMIT>::iterator> get_wait_handle_and_handle_insert_iterator() {
        for (uint8_t i = 0; i < static_cast<uint8_t>(wait_handles.size()); ++i) {
            if (wait_handles[i].value != i) {
                assert(wait_handles[i].value > i);
                wait_handles.insert(wait_handles.begin() + i, i);
                return std::make_pair(wait_handle{ static_cast<uint8_t>(i) }, handles.begin() + i);
            }
        }

        wait_handle &current_wait_handle = *wait_handles.push_back(wait_handle{ static_cast<uint8_t>(wait_handles.size()) });
        return std::make_pair(current_wait_handle, handles.end());
    }

#if defined(_MSC_VER)
    template <typename T>
    void add_inner(handle_type, wait_handle) {}

    void remove_inner(uint8_t) {}
#else
    template <typename T>
    void add_inner(handle_type handle, wait_handle wait_handle) {
        add_to_epoll<T>(epoll, handle, wait_handle.value);
    }

    void remove_inner(uint8_t i) {
        epoll.del(handles[i], true);
    }
#endif

    inplace_vector<handle_type, DYNAMIC_WAIT_POOL_LIMIT> handles;
    inplace_vector<wait_handle, DYNAMIC_WAIT_POOL_LIMIT> wait_handles;

#if !defined(_MSC_VER)
    ndk::epoll epoll;
#endif
};

}