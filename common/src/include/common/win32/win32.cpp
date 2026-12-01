#include "win32.hpp"

#include <common/encoding.hpp>

#include <print>

namespace w32 {

[[noreturn]] void wsa_error(std::string_view function) {
    int code = WSAGetLastError();
    error_code(function, code);
}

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

WSABUF get_wsabuf(std::span<std::byte> buffer) {
    if (buffer.size() > std::numeric_limits<ULONG>::max() || buffer.size() > std::numeric_limits<DWORD>::max()) {
        throw std::runtime_error("Invalid buffer size");
    }

    WSABUF wsabuf{};
    wsabuf.buf = reinterpret_cast<CHAR *>(buffer.data());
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

#pragma region socket

template <const char Function[]>
bool socket::check_receive_result(int result) {
    if (result == 0) {
        return true;
    } else {
        if (result == SOCKET_ERROR) {
            if (int code = WSAGetLastError(); code == WSA_IO_PENDING) {
                return false;
            } else {
                wsa_error(Function);
            }
        } else {
            socket_error(Function, result);
        }
    }
}

socket::socket() {
    if (handle = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, NULL, 0, WSA_FLAG_OVERLAPPED); handle == INVALID_SOCKET) {
        wsa_error("WSASocketW");
    }
}

socket::socket(socket &&other) {
    std::swap(handle, other.handle);
}

socket &socket::operator=(socket &&other) {
    close();
    std::swap(handle, other.handle);
    return *this;
}

socket::~socket() {
    close();
}

void socket::close() {
    if (handle != INVALID_SOCKET) {
        if (closesocket(handle) == 0) {
            handle = INVALID_SOCKET;
        } else {
            wsa_error("closesocket");
        }
    }
}

void socket::connect(const SOCKADDR_IN &address) {
    if (int result = WSAConnect(handle, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address), NULL, NULL, NULL, NULL); result != 0) {
        socket_error("WSAConnect", result);
    }
}

void socket::bind(const SOCKADDR_IN &address) {
    if (int result = ::bind(handle, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address)); result != 0) {
        socket_error("bind", result);
    }
}

void socket::send(std::span<std::byte> buffer) {
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_sent;
    if (int result = WSASend(handle, &wsabuf, 1, &bytes_sent, 0, NULL, NULL); result != 0) {
        socket_error("WSASend", result);
    }

    if (bytes_sent != static_cast<DWORD>(buffer.size())) {
        throw std::runtime_error(std::format("Invalid number of bytes sent: expected {} but {} were sent", buffer.size(), bytes_sent));
    }
}

void socket::send_to(std::span<std::byte> buffer, const SOCKADDR_IN &address) {
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_sent;
    if (int result = WSASendTo(handle, &wsabuf, 1, &bytes_sent, 0, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address), NULL, NULL); result != 0) {
        socket_error("WSASendTo", result);
    }

    if (bytes_sent != static_cast<DWORD>(buffer.size())) {
        throw std::runtime_error(std::format("Invalid number of bytes sent: expected {} but {} were sent", buffer.size(), bytes_sent));
    }
}

std::span<std::byte> socket::get_subspan(const DWORD &bytes_received, const std::span<std::byte> &buffer) {
    if (bytes_received < 0) {
        throw std::runtime_error("Negative number of bytes received");
    }

    if (bytes_received > buffer.size()) {
        throw std::runtime_error("Number of bytes received is greater than buffer size");
    }

    return buffer.subspan(0, bytes_received);
}

[[nodiscard]] std::optional<std::span<std::byte>> socket::receive(std::span<std::byte> buffer, OVERLAPPED &overlapped) {
    static constexpr char FUNCTION_NAME[] = "WSARecv";
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_received;
    DWORD flags = 0;
    if (!check_receive_result<FUNCTION_NAME>(WSARecv(handle, &wsabuf, 1, &bytes_received, &flags, &overlapped, NULL))) {
        return std::nullopt;
    }

    return get_subspan(bytes_received, buffer);
}

[[nodiscard]] std::optional<std::span<std::byte>> socket::receive_from(std::span<std::byte> buffer, OVERLAPPED &overlapped, SOCKADDR_IN &address, INT &address_length) {
    static constexpr char FUNCTION_NAME[] = "WSARecvFrom";
    WSABUF wsabuf = get_wsabuf(buffer);
    DWORD bytes_received;
    DWORD flags = 0;
    address_length = sizeof(address);
    if (!check_receive_result<FUNCTION_NAME>(WSARecvFrom(handle, &wsabuf, 1, &bytes_received, &flags, reinterpret_cast<SOCKADDR *>(&address), &address_length, &overlapped, NULL))) {
        return std::nullopt;
    }

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("Unexpected address length: got {} bytes but expected {}", address_length, sizeof(address)));
    }

    return get_subspan(bytes_received, buffer);
}

[[nodiscard]] std::span<std::byte> socket::get_overlapped_result(std::span<std::byte> buffer, OVERLAPPED &overlapped) {
    DWORD bytes_received;
    DWORD flags;
    if (BOOL result = WSAGetOverlappedResult(handle, &overlapped, &bytes_received, FALSE, &flags); result != TRUE) {
        bool_error("WSAGetOverlappedResult", result);
    }

    return get_subspan(bytes_received, buffer);
}

[[nodiscard]] SOCKADDR_IN socket::local_address() const {
    SOCKADDR_IN address;
    int address_length = sizeof(address);
    if (int result = getsockname(handle, reinterpret_cast<SOCKADDR *>(&address), &address_length); result != 0) {
        socket_error("getsockname", result);
    }

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("Address length changed from {} to {}", sizeof(address), address_length));
    }

    return address;
}

[[nodiscard]] SOCKADDR_IN socket::remote_address() const {
    SOCKADDR_IN address;
    int address_length = sizeof(address);
    if (int result = getpeername(handle, reinterpret_cast<SOCKADDR *>(&address), &address_length); result != 0) {
        socket_error("getpeername", result);
    }

    if (address_length != sizeof(address)) {
        throw std::runtime_error(std::format("Address length changed from {} to {}", sizeof(address), address_length));
    }

    return address;
}

void socket::cancel() {
    if (CancelIo(reinterpret_cast<HANDLE>(handle)) == 0) {
        error("CancelIo");
    }
}

void socket::set_broadcast() {
    static constexpr BOOL BROADCAST_OPTION = TRUE;
    if (int result = setsockopt(handle, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&BROADCAST_OPTION), sizeof(BROADCAST_OPTION)); result != 0) {
        socket_error("setsockopt", result);
    }
}

[[nodiscard]] SOCKET socket::base() const {
    return handle;
}

[[noreturn]] void socket::socket_error(std::string_view function, int result) {
    if (result == SOCKET_ERROR) {
        wsa_error(function);
    } else {
        int code = WSAGetLastError();
        socket_error_code(function, result, code);
    }
}

[[noreturn]] void socket::socket_error_code(std::string_view function, int result, int code) {
    std::string description = get_win32_error_from_code(code);
    throw std::runtime_error(std::format("{} failed but returned {} instead of SOCKET_ERROR ({}); error code {} ({}) is set", function, result, SOCKET_ERROR, code, description));
}

[[noreturn]] void socket::bool_error(std::string_view function, BOOL result) {
    if (result == FALSE) {
        wsa_error(function);
    } else {
        int code = WSAGetLastError();
        std::string description = get_win32_error_from_code(code);
        throw std::runtime_error(std::format("{} failed but returned {} instead of FALSE ({}); error code {} ({}) is set", function, result, FALSE, code, description));
    }
}

#pragma endregion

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

static w32::handle open_file(std::string_view path) {
    HANDLE handle = CreateFileW(utf::convert(path).data(), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle != INVALID_HANDLE_VALUE) {
        return w32::handle{ handle };
    } else {
        throw std::runtime_error("Couldn't open file");
    }
}

struct File_Times {
    FILETIME creation;
    FILETIME last_access;
    FILETIME last_write;
};

static File_Times get_file_times(std::string_view path) {
    w32::handle file = open_file(path);
    File_Times ft;
    if (GetFileTime(file.base(), &ft.creation, &ft.last_access, &ft.last_write) != 0) {
        if (ft.creation.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (creation time)"); }
        if (ft.last_access.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (last access time)"); }
        if (ft.last_write.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (last write time)"); }
        return ft;
    } else {
        w32::error("GetFileTime");
    }
}

static File_Type get_file_type(DWORD attributes) {
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        throw std::runtime_error("Can't get file type for invalid attributes");
    }

    if (attributes & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) {
        return File_Type::Other;
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return File_Type::Directory;
    }

    if (attributes & FILE_ATTRIBUTE_ARCHIVE) {
        return File_Type::File;
    }

    return File_Type::Other;
}

static uint64_t filetime_to_unix_epoch(FILETIME filetime) {
    ULARGE_INTEGER large_integer{};
    large_integer.HighPart = filetime.dwHighDateTime;
    large_integer.LowPart = filetime.dwLowDateTime;
    uint64_t epoch = (large_integer.QuadPart - 116444736000000000LL) / 10000000LL;
    return epoch;
}

Directory_Listing get_directory_listing(std::string path) {
    const size_t original_path_size = path.size();
    path.append_range("\\*");

    // TODO: Ensure the path doesn't get written with the query bit appended.

    WIN32_FIND_DATAW find_data;
    HANDLE handle = FindFirstFileW(utf::convert(path).data(), &find_data);
    if (handle != INVALID_HANDLE_VALUE) {
        w32::error("FindFirstFileW");
    }

    std::vector<Directory_Entry> entries;
    while (true) {
        File_Type file_type = get_file_type(find_data.dwFileAttributes);

        if (file_type == File_Type::Other) {
            goto NEXT_FILE;
        }

        {
            std::string file_name = utf::convert(find_data.cFileName);
            path.resize(original_path_size + 1 + file_name.size()); // Formatted size for original_path/file_name.
            std::format_to(path.begin() + original_path_size, "/{}", file_name);
            File_Times file_times = get_file_times(path);

            // TODO: Ensure the path doesn't get used while it's the full path to the directory entry.

            entries.emplace_back(
                filetime_to_unix_epoch(file_times.creation),
                filetime_to_unix_epoch(file_times.last_access),
                filetime_to_unix_epoch(file_times.last_write),
                std::move(file_name),
                file_type);
        }

    NEXT_FILE:

        if (FindNextFileW(handle, &find_data) == 0) {
            const DWORD error_code = GetLastError();
            if (error_code == ERROR_NO_MORE_FILES) {
                FindClose(handle);
                break;
            } else {
                w32::error_code("FindNextFileW", error_code);
            }
        }
    }

    path.resize(original_path_size);
    return { std::move(path), std::move(entries) };
}