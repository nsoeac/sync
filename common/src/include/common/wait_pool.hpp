#pragma once

#include <common/synchronisation.hpp>

namespace lib {

template <uint32_t N>
    requires(N <= std::numeric_limits<int32_t>::max())
struct wait_pool {
    template <typename T>
    void add(uint32_t index, const T &wait_object) {
#if defined(_MSC_VER)
        count = std::max(index + 1, count);

        if (wait_objects[index]) {
            print_warn("Replacing wait object at index {}", index);
        }

        if constexpr (std::is_same_v<T, socket>) {
            wait_objects[index] = wait_object.synchronisation_handle();
        } else if constexpr (std::is_same_v<T, jthread>) {
            wait_objects[index] = wait_object.stop_token();
        } else if constexpr ((std::is_same_v<T, event>) || (std::is_same_v<T, repeater>)) {
            wait_objects[index] = wait_object.base();
        }
#else
#endif
    }

    uint32_t wait() {
#if defined(_MSC_VER)
        DWORD wait_result = w32::wait_for_multiple_objects({ wait_objects.begin(), count });
        return static_cast<uint32_t>(wait_result);
#else
#endif
    }
private:
#if defined(_MSC_VER)
    uint32_t count = 0; // Always max index + 1.
    std::array<handle_type, N> wait_objects;
#else
    ndk::epoll epoll;
#endif
};

}