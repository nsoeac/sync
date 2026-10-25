#pragma once

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <string>

void print_error(std::string_view string);
void print_warn(std::string_view string);
void print_info(std::string_view string);
void print_debug(std::string_view string);
void print_verbose(std::string_view string);

namespace w32 {

[[noreturn]] void error_code(std::string_view function, DWORD error_code);
[[noreturn]] void error(std::string_view function);
[[noreturn]] void error_wsa(std::string_view function);
void hresult(HRESULT result);
HANDLE module_handle();
std::string cwd();
void close(HANDLE &handle);
HANDLE duplicate(HANDLE handle);

struct handle {
    handle() = default;
    explicit handle(HANDLE handle);
    ~handle();
    handle(const handle &);
    handle &operator=(const handle &);
    handle &operator=(const HANDLE &handle);
    handle(handle &&other);
    handle &operator=(handle &&other);
    HANDLE base() const;
    operator bool() const;
protected:
    HANDLE handle_ = NULL;
};

void wait(const handle &handle);

struct thread : handle {
    thread() = default;
    explicit thread(HANDLE handle, std::string_view thread_name = "");
    thread(const thread &) = delete;
    thread &operator=(const thread &) = delete;
    thread(thread &&) = default;
    thread &operator=(thread &&) = default;
    ~thread();
    void join();
};

struct event : handle {
    event() = default;
    explicit event(bool manual_reset, bool initial_state);
};

static_assert(sizeof(handle) == sizeof(HANDLE));

void set(const handle &event_handle);
void reset(const handle &event_handle);

}