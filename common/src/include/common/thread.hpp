#pragma once

#if defined(_MSC_VER)
#include "win32/win32.hpp"
#else
#include "ndk/ndk.hpp"
#endif

namespace lib {

namespace threads {

#if defined(_MSC_VER)
using base_type = w32::thread;
using handle_type = HANDLE;
using argument_type = LPVOID;
using return_type = DWORD;
#else
using base_type = ndk::thread;
using handle_type = pthread_t;
using argument_type = void *;
using return_type = void *;
#endif

using entry_point_type = return_type (*)(argument_type);

struct thread : base_type {
    thread() = default;
    thread(entry_point_type entry_point, void *argument, std::string_view name = "");
private:
    static handle_type create_handle(entry_point_type start_routine, void *argument);
    static base_type create_thread(entry_point_type start_routine, void *argument, std::string_view name);
};

}

using thread = threads::thread;

}