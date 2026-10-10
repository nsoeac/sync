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
void close(HANDLE& handle);

struct Handle {
private:
    HANDLE handle_ = NULL;
public:
    Handle() = default;
    Handle(HANDLE handle);
    ~Handle();
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    Handle(Handle &&other);
    Handle &operator=(Handle &&other);
    HANDLE handle() const;
};

}