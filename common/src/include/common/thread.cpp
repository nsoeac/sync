#include "thread.hpp"

namespace lib {

namespace threads {

thread::thread(return_type (*entry_point)(void *), void *argument, std::string_view name) : base_type{ create_thread(entry_point, argument, name) } {}

thread::thread(thread &&other) : base_type{ std::move(other) } {}

thread &thread::operator=(thread &&other) {
    join();
    base_type::operator=(std::move(other));
    return *this;
}

#if defined(_MSC_VER)

handle_type thread::create_handle(entry_point_type entry_point, void *argument) {
    HANDLE handle = CreateThread(NULL, 0, entry_point, argument, 0, NULL);
    if (handle == NULL) {
        w32::error("CreateThread");
    }
    return handle;
}

#else

handle_type thread::create_handle(entry_point_type entry_point, void *argument) {
    pthread_t handle;
    int result = pthread_create(&handle, nullptr, entry_point, argument);
    if (result != 0) {
        ndk::error("pthread_create", result);
    }
    return handle;
}

#endif

base_type thread::create_thread(entry_point_type entry_point, void *argument, std::string_view name) {
    handle_type handle = create_handle(entry_point, argument);
    if (!name.empty()) {
        return base_type{ handle, name };
    } else {
        return base_type{ handle };
    }
}

[[nodiscard]] bool thread::joinable() const {
    lock lock{ mutex };
    return base_type::joinable();
}

void thread::join() {
    lock lock{ mutex };
    return base_type::join();
}

jthread &jthread::operator=(jthread &&other) {
    join();
    std::swap(thread, other.thread);
    std::swap(stop_token_, other.stop_token_);
    return *this;
}

lib::handle_type jthread::stop_token() const {
    return stop_token_.base();
}

void jthread::join() {
    stop_token_.signal();
    thread.join();
}

jthread::jthread(entry_point_type entry_point, void *argument, std::string_view name) : thread{ entry_point, argument, name } {}

jthread::~jthread() {
    join();
}

}

}