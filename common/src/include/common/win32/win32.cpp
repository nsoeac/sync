#include "win32.hpp"

#include <common/networking.hpp>
#include <common/encoding.hpp>

#include <print>

namespace w32 {

namespace detail {

[[nodiscard]] bool is_signaled(const HANDLE &handle) {
    DWORD result = WaitForSingleObject(handle, 0);
    if (result == WAIT_OBJECT_0) {
        return true;
    } else if (result == WAIT_TIMEOUT) {
        return false;
    } else {
        error("WaitForSingleObject");
    }
}

}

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

template <size_t S>
WSABUF get_wsabuf(const lib::inplace_vector<std::byte, S> &buffer) {
    if ((buffer.capacity() > std::numeric_limits<ULONG>::max()) || (buffer.capacity() > std::numeric_limits<DWORD>::max())) {
        throw std::runtime_error("Invalid buffer size");
    }

    WSABUF wsabuf = {};
    wsabuf.buf = reinterpret_cast<CHAR *>(const_cast<std::byte *>(buffer.data()));
    wsabuf.len = static_cast<ULONG>(buffer.capacity());
    return wsabuf;
}

WSABUF get_wsabuf(std::span<const std::byte> buffer) {
    if ((buffer.size() > std::numeric_limits<ULONG>::max()) || (buffer.size() > std::numeric_limits<DWORD>::max())) {
        throw std::runtime_error("Invalid buffer size");
    }

    WSABUF wsabuf = {};
    wsabuf.buf = reinterpret_cast<CHAR *>(const_cast<std::byte *>(buffer.data()));
    wsabuf.len = static_cast<ULONG>(buffer.size());
    return wsabuf;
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

static HANDLE get_current_process_handle() {
    HANDLE handle = GetCurrentProcess();
    return handle;
}

HANDLE duplicate(HANDLE handle) {
    if (handle != NULL) {
        HANDLE process = get_current_process_handle();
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

handle::handle(handle &&other) {
    std::swap(this->handle_, other.handle_);
}

handle &handle::operator=(handle &&other) {
    close(handle_);
    std::swap(this->handle_, other.handle_);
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
    join();
}

void thread::join() {
    if (joinable()) {
        wait(*this);
        close(handle_);
    }
}

[[nodiscard]] bool thread::joinable() const {
    return *this;
}

event::event(bool manual_reset, bool initial_state) {
    handle_ = CreateEventW(NULL, manual_reset, initial_state, NULL);
    if (handle_ == 0) {
        error("CreateEventW");
    }
}

void event::signal() {
    if (SetEvent(this->handle_) == 0) {
        error("SetEvent");
    }
}

void event::reset() {
    if (ResetEvent(this->handle_) == 0) {
        error("ResetEvent");
    }
}

void event::wait() const {
    w32::wait(*this);
}

[[nodiscard]] bool event::signaled() const {
    return detail::is_signaled(this->handle_);
}

timer::timer(bool manual_reset) {
    handle_ = CreateWaitableTimerW(NULL, manual_reset, NULL);
    if (handle_ == NULL) {
        error("CreateWaitableTimerW");
    }
}

void timer::disarm() {
    if (CancelWaitableTimer(this->handle_) == 0) {
        error("CancelWaitableTimer");
    }
}

void timer::signal() {
    arm_implementation({}, {});
}

[[nodiscard]] bool timer::signaled() const {
    return detail::is_signaled(this->handle_);
}

void timer::arm_implementation(const LARGE_INTEGER &due, const LONG &period) {
    if (SetWaitableTimer(this->handle_, &due, period, NULL, NULL, FALSE) == 0) {
        error("SetWaitableTimer");
    }
}

void close_socket(SOCKET &socket) {
    if (socket != INVALID_SOCKET) {
        if (closesocket(socket) == 0) {
            socket = INVALID_SOCKET;
        } else {
            error_wsa("closesocket");
        }
    }
}

thread::thread(thread &&other) {
    handle_ = other.handle_;
    other.handle_ = NULL;
}

thread &thread::operator=(thread &&other) {
    if (*this) {
        throw std::runtime_error("Shouldn't move into this thread which hasn't been joined yet");
    }

    handle_ = other.handle_;
    other.handle_ = NULL;
    return *this;
}

socket::socket(const ADDRINFO &hints) {
    socket_ = WSASocketW(hints.ai_family, hints.ai_socktype, hints.ai_protocol, NULL, 0, WSA_FLAG_OVERLAPPED);
    if (socket_ == INVALID_SOCKET) {
        error_wsa("WSASocketW");
    }
}

void socket::connect(const SOCKADDR_IN &address) {
    if (WSAConnect(socket_, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address), NULL, NULL, NULL, NULL) == SOCKET_ERROR) {
        error_wsa("WSAConnect");
    }
}

void socket::bind(const SOCKADDR_IN &address) {
    if (::bind(socket_, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address)) == SOCKET_ERROR) {
        error_wsa("bind");
    }
}

void socket::send(std::span<const std::byte> buffer) {
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_sent = 0;
    if (WSASend(socket_, &wsabuf, 1, &bytes_sent, 0, NULL, NULL) != 0) {
        error_wsa("WSASend");
    }
}

void socket::send_to(std::span<const std::byte> buffer, const SOCKADDR_IN &address) {
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_sent = 0;
    if (WSASendTo(socket_, &wsabuf, 1, &bytes_sent, 0, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address), NULL, NULL) != 0) {
        error_wsa("WSASend");
    }

    if (bytes_sent != static_cast<DWORD>(buffer.size())) {
        throw std::runtime_error(std::format("Invalid number of bytes sent: expected {} but {} were sent", buffer.size(), bytes_sent));
    }
}

[[nodiscard]] std::optional<std::span<std::byte>> socket::receive(struct lib::networking::receive_state &resource) {
    WSABUF wsabuf = get_wsabuf(resource.buffer);
    DWORD bytes_received = 0;
    DWORD flags = 0;
    resource.reset();
    int result = WSARecv(socket_, &wsabuf, 1, &bytes_received, &flags, &resource.overlapped, NULL);
    if (result == 0) {
        assert(bytes_received <= resource.buffer.capacity());
        return std::span{ resource.buffer.begin(), bytes_received };
    } else {
        assert(result == SOCKET_ERROR);
        return handle_async_failure();
    }
}

[[nodiscard]] std::optional<std::span<std::byte>> socket::receive_from(struct lib::networking::receive_state &resource) {
    WSABUF wsabuf = get_wsabuf(resource.buffer);
    DWORD bytes_received = 0;
    DWORD flags = 0;
    resource.reset();
    while (true) {
        int result = WSARecvFrom(socket_, &wsabuf, 1, &bytes_received, &flags, reinterpret_cast<SOCKADDR *>(&resource.from_address), &resource.address_length, &resource.overlapped, NULL);

        if (resource.address_length != sizeof(resource.from_address)) {
            throw std::runtime_error(std::format("Unexpected address length: got {} bytes but expected {}", resource.address_length, sizeof(resource.from_address)));
        }

        if (result == 0) {
            assert(bytes_received <= resource.buffer.capacity());
            return std::span{ resource.buffer.begin(), bytes_received };
        } else {
            assert(result == SOCKET_ERROR);
            return handle_async_failure();
        }
    }
}

[[nodiscard]] std::span<std::byte> socket::get_overlapped_result(struct lib::networking::receive_state &resource) {
    DWORD bytes_received = 0;
    DWORD flags = 0;
    if (WSAGetOverlappedResult(socket_, &resource.overlapped, &bytes_received, FALSE, &flags) != TRUE) {
        error_wsa("WSAGetOverlappedResult");
    }

    assert(bytes_received <= resource.buffer.capacity());
    return { resource.buffer.begin(), bytes_received };
}

[[nodiscard]] SOCKADDR_IN socket::local_address() const {
    SOCKADDR_IN address;
    int address_length = sizeof(address);
    if (getsockname(socket_, reinterpret_cast<SOCKADDR *>(&address), &address_length) == SOCKET_ERROR) {
        error_wsa("getsockname");
    }

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("Address length changed from {} to {}", sizeof(address), address_length));
    }

    return address;
}

[[nodiscard]] SOCKADDR_IN socket::remote_address() const {
    SOCKADDR_IN address;
    int address_length = sizeof(address);
    if (getpeername(socket_, reinterpret_cast<SOCKADDR *>(&address), &address_length) == SOCKET_ERROR) {
        error_wsa("getpeername");
    }

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("Address length changed from {} to {}", sizeof(address), address_length));
    }

    return address;
}

void socket::cancel() {
    if (CancelIo(reinterpret_cast<HANDLE>(socket_)) == 0) {
        error("CancelIo");
    }
}

void socket::set_broadcast() {
    static constexpr BOOL BROADCAST_OPTION = TRUE;
    if (setsockopt(socket_, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&BROADCAST_OPTION), sizeof(BROADCAST_OPTION)) == SOCKET_ERROR) {
        error_wsa("setsockopt");
    }
}

socket::~socket() {
    close_socket(socket_);
}

socket &socket::operator=(socket &&other) {
    close_socket(socket_);
    std::swap(socket_, other.socket_);
    return *this;
}

[[nodiscard]] SOCKET socket::base() const {
    return socket_;
}

std::nullopt_t socket::handle_async_failure() {
    int code = WSAGetLastError();
    if (code == WSA_IO_PENDING) {
        return std::nullopt;
    } else {
        error_code("WSARecvFrom", code);
    }
}

DWORD wait_for_multiple_objects(std::span<const HANDLE> handles) {
    DWORD wait_result = WaitForMultipleObjects(static_cast<DWORD>(handles.size()), reinterpret_cast<const HANDLE *>(handles.data()), FALSE, INFINITE);
    bool wait_succeeded = (wait_result >= WAIT_OBJECT_0) && (wait_result < (WAIT_OBJECT_0 + static_cast<DWORD>(handles.size())));
    if (wait_succeeded) {
        DWORD wait_index = wait_result - WAIT_OBJECT_0;
        return wait_index;
    } else {
        error("WaitForMultipleObjects");
    }
}

mutex::mutex() {
    handle_ = CreateMutexW(NULL, FALSE, NULL);
    if (handle_ == NULL) {
        error("CreateMutexW");
    }
}

void mutex::lock() const {
    wait(*this);
}

void mutex::release() const {
    if (ReleaseMutex(handle_) == 0) {
        error("ReleaseMutex");
    }
}

}

namespace lib {

namespace logging {

void print(std::string_view string) {
    std::print("{}", string);
}

}

}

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