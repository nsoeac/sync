#pragma once

#include <windows.h>

#include <string>
#include <vector>
#include <chrono>

[[noreturn]] void throw_win32(std::string_view function, DWORD error_code);
[[noreturn]] void throw_win32(std::string_view function);
void hresult(HRESULT result);

HANDLE get_module_handle();
std::string get_working_directory();

void close_handle(HANDLE &handle);

bool check_file_exists(std::string_view path);
bool check_directory_exists(std::string_view path);
[[nodiscard]] std::vector<std::byte> read_file(std::string_view path);
void create_directory(std::string_view path);
void copy_file(std::string_view from, std::string_view to);

std::string filetime_to_string(FILETIME &file_time);
std::strong_ordering operator<=>(const FILETIME &left, const FILETIME &right);

template <typename T, typename U>
constexpr LONGLONG to_100ns_intervals(std::chrono::duration<T, U> duration) {
    LONGLONG timer_period = static_cast<LONGLONG>(std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count() / 100);
    return timer_period;
}

class Handle {
    HANDLE handle;
public:
    Handle();
    Handle(HANDLE handle);
    Handle(const Handle &) = delete;
    Handle(Handle &&other);
    Handle &operator=(HANDLE handle);
    ~Handle();
    operator bool() const;
    operator HANDLE() const;
};