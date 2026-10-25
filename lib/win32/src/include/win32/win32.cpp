#include "win32.hpp"

#include <encoding/encoding.hpp>

#include <print>

#include <comdef.h>

void print_error(std::string_view string) {
    std::println("\x1B[31m{}\x1B[m", string);
}

void print_warn(std::string_view string) {
    std::println("\x1B[33m{}\x1B[m", string);
}

void print_info(std::string_view string) {
    std::println("\x1B[32m{}\x1B[m", string);
}

void print_debug(std::string_view string) {
    std::println("\x1B[34m{}\x1B[m", string);
}

void print_verbose(std::string_view string) {
    std::println("{}", string);
}

namespace w32 {

namespace {

std::string get_win32_error_from_code(DWORD error_code) {
    LPWSTR buffer = NULL;
    DWORD length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_ALLOCATE_BUFFER, NULL, error_code, 0, (LPWSTR)&buffer, 0, nullptr);

    if (length == 0) {
        std::string error = std::format("FormatMessageW failed with error {}", error_code);
        std::println("{}", error);
        throw std::runtime_error(error);
    }

    std::wstring_view view{ buffer, length };
    std::string message = utf::convert(view);

    if (LocalFree(buffer) != NULL) {
        std::string error = std::format("FormatMessageW failed with error {}", GetLastError());
        std::println("{}", error);
        throw std::runtime_error(error);
    }
    return message;
}

}

[[noreturn]] void error_code(std::string_view function, DWORD error_code) {
    std::string error = std::format("{} failed with error {}: {}", function, error_code, get_win32_error_from_code(error_code));
    std::println("{}", error);
    throw std::runtime_error(error);
}

[[noreturn]] void error(std::string_view function) {
    DWORD error_code = GetLastError();
    w32::error_code(function, error_code);
}

[[noreturn]] void error_wsa(std::string_view function) {
    int error_code = WSAGetLastError();
    w32::error_code(function, error_code);
}

void hresult(HRESULT result) {
    auto append_string = [](std::string &buffer, const wchar_t *string) -> void {
        if (string == nullptr) {
            return;
        }

        std::wstring_view view{ string };
        std::string converted = utf::convert(view);
        buffer += "\n" + converted;
    };

    if (!SUCCEEDED(result)) {
        _com_error com_error(result);
        const wchar_t *message = com_error.ErrorMessage();
        std::string error;
        if (message != nullptr) {
            error = std::format("HRESULT {}: {}", result, utf::convert(message));
        } else {
            error = std::format("HRESULT {}: Could not convert message", result);
        }
        append_string(error, com_error.Description());
        append_string(error, com_error.HelpFile());
        append_string(error, com_error.Source());
        std::println("{}", error);
        throw std::runtime_error(error);
    }
}

HANDLE module_handle() {
    if (HANDLE handle = GetModuleHandleW(NULL); handle != NULL) {
        return handle;
    } else {
        error("GetModuleHandleW");
    }
}

std::string cwd() {
    DWORD length = GetCurrentDirectoryW(0, NULL);

    if (length == 0) {
        error("GetCurrentDirectoryW");
    }

    std::wstring cwd;
    cwd.resize(length);
    DWORD length_written = GetCurrentDirectoryW(length, cwd.data());

    if (length != (length_written + 1)) {
        std::string error = std::format("GetCurrentDirectoryW returned an unexpected number of characters: {} (expected {} - 1)", length_written, length);
        std::println("{}", error);
        throw std::runtime_error(error);
    }

    return utf::convert(cwd);
}

void close(HANDLE &handle) {
    if (handle != NULL) {
        if (CloseHandle(handle) != 0) {
            handle = NULL;
        } else {
            error("CloseHandle");
        }
    }
}

HANDLE duplicate(HANDLE handle) {
    if (handle != NULL) {
        HANDLE process = GetCurrentProcess();
        HANDLE new_handle = NULL;
        if (DuplicateHandle(process, handle, process, &new_handle, 0, FALSE, DUPLICATE_SAME_ACCESS) == 0) {
            error("DuplicateHandle");
        }
        if (new_handle == NULL) {
            throw std::runtime_error("DuplicateHandle failed silently");
        }
        return new_handle;
    } else {
        return NULL;
    }
}

handle::handle(HANDLE handle) : handle_(handle) {}

handle::~handle() {
    close(handle_);
}

handle::handle(const handle &other) {
    handle_ = duplicate(other.handle_);
}

handle &handle::operator=(const handle &other) {
    close(handle_);
    handle_ = duplicate(other.handle_);
    return *this;
}

handle &handle::operator=(const HANDLE &handle) {
    close(handle_);
    handle_ = duplicate(handle);
    return *this;
}

handle::handle(handle &&other) {
    close(handle_);
    handle_ = other.handle_;
    other.handle_ = NULL;
}

handle &handle::operator=(handle &&other) {
    close(handle_);
    handle_ = other.handle_;
    other.handle_ = NULL;
    return *this;
}

HANDLE handle::base() const {
    return handle_;
}

handle::operator bool() const {
    return handle_ != NULL;
}

void wait(const handle &handle) {
    if (WaitForSingleObject(handle.base(), INFINITE) != WAIT_OBJECT_0) {
        error("WaitForSingleObject");
    }
}

thread::thread(HANDLE handle, std::string_view thread_name) : handle(handle) {
    if (!thread_name.empty()) {
        std::wstring wide_thread_name = utf::convert(thread_name);
        hresult(SetThreadDescription(handle_, wide_thread_name.data()));
    } else {
        hresult(SetThreadDescription(handle_, L"Application-defined thread"));
    }
}

thread::~thread() {
    if (*this) {
        wait(*this);
    }
}

void thread::join() {
    if (*this) {
        wait(*this);
        close(handle_);
    } else {
        throw std::runtime_error("Can't wait on invalid thread");
    }
}

void set(const handle &event_handle) {
    if (SetEvent(event_handle.base()) == 0) {
        w32::error("SetEvent");
    }
}

void reset(const handle &event_handle) {
    if (ResetEvent(event_handle.base()) == 0) {
        w32::error("ResetEvent");
    }
}

event::event(bool manual_reset, bool initial_state) {
    handle_ = CreateEventW(NULL, manual_reset, initial_state, NULL);
    if (handle_ == 0) {
        error("CreateEventW");
    }
}

}