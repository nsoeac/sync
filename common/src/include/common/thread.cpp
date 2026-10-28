#include "thread.hpp"

namespace lib {

namespace threads {

thread::thread(return_type (*entry_point)(void *), void *argument, std::string_view name) : base_type{ create_thread(entry_point, argument, name) } {}

#if defined(_MSC_VER)

handle_type thread::create_handle(return_type (*start_routine)(void *), void *argument) {
    HANDLE handle = CreateThread(NULL, 0, start_routine, argument, 0, NULL);
    if (handle == NULL) {
        w32::error("CreateThread");
    }
    return handle;
}

#else

handle_type thread::create_handle(return_type (*start_routine)(void *), void *argument) {
    pthread_t handle;
    int result = pthread_create(&handle, nullptr, start_routine, argument);
    if (result != 0) {
        ndk::error("pthread_create", result);
    }
    return handle;
}

#endif

base_type thread::create_thread(return_type (*start_routine)(void *), void *argument, std::string_view name) {
    handle_type handle = create_handle(start_routine, argument);
    if (!name.empty()) {
        return base_type{ handle, name };
    } else {
        return base_type{ handle };
    }
}

}

}