#pragma once

#include <common/synchronisation.hpp>

namespace lib {

namespace threads {

#if defined(_MSC_VER)
using thread_type = w32::thread;
using thread_handle_type = HANDLE;
using argument_type = LPVOID;
using return_type = DWORD;
#else
using thread_type = ndk::thread;
using thread_handle_type = pthread_t;
using argument_type = void *;
using return_type = void *;
#endif

using entry_point_type = return_type (*)(argument_type);

struct thread : protected thread_type {
    thread() = default;
    thread(entry_point_type entry_point, void *argument, std::string_view name = "");
    thread(thread &&other);
    thread &operator=(thread &&other);
    [[nodiscard]] bool joinable() const;
    void join();
private:
    mutex mutex;
    static thread_handle_type create_handle(entry_point_type start_routine, void *argument);
    static thread_type create_thread(entry_point_type start_routine, void *argument, std::string_view name);
};

struct jthread {
    jthread() = default;
    jthread(entry_point_type entry_point, void *argument, std::string_view name = "");
    ~jthread();
    jthread &operator=(jthread &&other);
    lib::handle_type stop_token() const;
    void join();
private:
    thread thread;
    event stop_token_;
};

}

using thread = threads::thread;
using jthread = threads::jthread;

}