#include "thread.hpp"

namespace lib {

namespace threads {

thread::arguments::arguments(void (*entry_point)(void *), void *argument) : entry_point(entry_point), argument(argument) {}

thread::thread(void (*entry_point)(void *), void *argument, std::string_view name) : base_type{ create_thread(entry_point, argument, name) } {}

return_type thread::entry_point(argument_type argument) {
    thread::arguments &arguments = *reinterpret_cast<thread::arguments *>(argument);
    arguments.entry_point(arguments.argument);
    return {};
};

#if defined(_MSC_VER)

handle_type thread::create_handle(void (*start_routine)(void *), void *argument) {
    arguments arguments{ start_routine, argument };
    HANDLE handle = CreateThread(NULL, 0, entry_point, &arguments, 0, NULL);
    if (handle == NULL) {
        w32::error("CreateThread");
    }
    return handle;
}

#else

handle_type thread::create_handle(void (*start_routine)(void *), void *argument) {
    pthread_t handle;
    arguments arguments{ start_routine, argument };
    int result = pthread_create(&handle, nullptr, entry_point, &arguments);
    if (result != 0) {
        ndk::error("pthread_create", result);
    }
    return handle;
}

#endif

base_type thread::create_thread(void (*start_routine)(void *), void *argument, std::string_view name) {
    handle_type handle = create_handle(start_routine, argument);
    if (!name.empty()) {
        return base_type{ handle, name };
    } else {
        return base_type{ handle };
    }
}

}

}