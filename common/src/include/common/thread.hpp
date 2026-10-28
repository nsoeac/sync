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

struct thread : base_type {
    struct arguments {
        void (*entry_point)(void *);
        void *argument;
        arguments(void (*entry_point)(void *), void *argument);
    };
    thread() = default;
    thread(void (*entry_point)(void *), void *argument, std::string_view name = "");
    static return_type entry_point(argument_type argument);
private:
    static handle_type create_handle(void (*start_routine)(void *), void *argument);
    static base_type create_thread(void (*start_routine)(void *), void *argument, std::string_view name);
};

}

using thread = threads::thread;

}