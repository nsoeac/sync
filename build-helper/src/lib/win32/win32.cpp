#include "win32.hpp"

#include <lib/encoding/encoding.hpp>

#include <comdef.h>
#include <shlobj.h>

#include <print>

#pragma region Throwing
static std::string get_win32_error_from_code(DWORD error_code) {
    LPWSTR buffer = NULL;
    if (FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_ALLOCATE_BUFFER, NULL, error_code, 0, (LPWSTR)&buffer, 0, nullptr) == 0) {
        std::println("FormatMessageW failed for error {}", error_code);
        abort();
    }

    size_t length = wcslen(buffer);
    std::string message = utf16_to_utf8({ buffer, buffer + length });

    return message;
}

void throw_win32(std::string_view function, DWORD error_code) {
    std::string error = std::format("{} failed with error {}: {}", function, error_code, get_win32_error_from_code(error_code));
    std::println("{}", error);
    throw std::runtime_error(error);
}

void throw_win32(std::string_view function) {
    DWORD error_code = GetLastError();
    throw_win32(function, error_code);
}

void hresult(HRESULT result) {
    if (!SUCCEEDED(result)) {
        _com_error error(result);
        const wchar_t *error_message = error.ErrorMessage();
        const wchar_t *description = error.Description();
        const wchar_t *help_file = error.HelpFile();
        const wchar_t *source = error.Source();
        GUID guid = error.GUID();

        auto print_valid_string = [](const wchar_t *string) -> void {
            if (string == nullptr) {
                return;
            }

            size_t length = wcslen(string);
            bool valid = (length != -1) && (length > 0);

            if (valid) {
                std::println("{}", utf16_to_utf8(string));
            }
        };

        std::println("HRESULT {}: {}", result, utf16_to_utf8(error_message));
        print_valid_string(description);
        print_valid_string(help_file);
        print_valid_string(source);

        abort();
    }
}
#pragma endregion

HANDLE get_module_handle() {
    HANDLE handle = GetModuleHandleW(NULL);

    if (handle == NULL) {
        throw_win32("GetModuleHandleW");
    }

    return handle;
}

std::string get_working_directory() {
    DWORD length = GetCurrentDirectoryW(0, NULL);

    if (length == 0) {
        throw_win32("GetCurrentDirectoryW");
    }

    std::wstring cwd(length, L'\0');
    DWORD characters_returned = GetCurrentDirectoryW(length, cwd.data());

    if (characters_returned == 0) {
        throw_win32("GetCurrentDirectoryW");
    }

    if (length != (characters_returned + 1)) {
        throw std::runtime_error("Unexpected number of characters returned from GetCurrentDirectoryW");
    }

    return utf16_to_utf8(cwd);
}

void close_handle(HANDLE &handle) {
    if ((handle != NULL) && (CloseHandle(handle) != 0)) {
        handle = NULL;
    } else {
        throw_win32("CloseHandle");
    }
}

bool check_file_exists(std::string_view path) {
    if (HANDLE handle = CreateFileW(utf8_to_utf16(path).data(), GENERIC_READ, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); handle != INVALID_HANDLE_VALUE) {
        close_handle(handle);
        return true;
    } else {
        // TODO: Handle the right error code for when it doesn't exist.
        throw_win32("CreateFileW");
    }
}

bool check_directory_exists(std::string_view path) {
    if (Handle handle = CreateFileW(utf8_to_utf16(path).data(), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_BACKUP_SEMANTICS, NULL)) {
        return true;
    } else {
        return false;
    }
}

[[nodiscard]] std::vector<std::byte> read_file(std::string_view path) {
    HANDLE handle = CreateFileW(utf8_to_utf16(path).data(), GENERIC_READ, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    if (handle == INVALID_HANDLE_VALUE) {
        throw_win32("CreateFileW");
    }

    LARGE_INTEGER file_size = {};

    if (GetFileSizeEx(handle, &file_size) == 0) {
        throw_win32("GetFileSizeEx");
    }

    if (file_size.QuadPart < 0) {
        throw std::runtime_error("Negative file size");
    } else if (file_size.QuadPart > std::numeric_limits<DWORD>::max()) {
        throw std::runtime_error("Oversized file"); // TODO: If this is ever used for files larger than the max for DWORD ReadFile needs to be called in a loop or something else has to be used.
    }

    std::vector<std::byte> contents{ static_cast<size_t>(file_size.QuadPart) };
    DWORD bytes_read = 0;

    if (ReadFile(handle, contents.data(), static_cast<DWORD>(contents.size()), &bytes_read, NULL) == FALSE) {
        throw_win32("ReadFile");
    }

    if (bytes_read != file_size.QuadPart) {
        throw std::runtime_error("Bytes read is not the same as the file size");
    }

    close_handle(handle);

    return contents;
}

void create_directory(std::string_view path) {
    if (path.size() >= 247) {
        throw std::runtime_error("Path is too long for SHCreateDirectoryExW");
    }

    if (int result = SHCreateDirectoryExW(NULL, utf8_to_utf16(path).data(), NULL); result != ERROR_SUCCESS) {
        if (result != ERROR_ALREADY_EXISTS) {
            throw_win32("SHCreateDirectoryExW");
        }
    }
}

void copy_file(std::string_view from, std::string_view to) {
    if (CopyFileW(utf8_to_utf16(from).data(), utf8_to_utf16(to).data(), FALSE) == 0) {
        throw_win32("CopyFileW");
    }
}

std::string filetime_to_string(FILETIME &file_time) {
    SYSTEMTIME system_time = {};

    if (FileTimeToSystemTime(&file_time, &system_time) == 0) {
        throw_win32("FileTimeToSystemTime");
    }

    int time_length = GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, 0, NULL, 0);

    if (time_length == 0) {
        throw_win32("GetTimeFormatEx");
    } else if (time_length < 0) {
        throw std::runtime_error("GetTimeFormatEx returned a negative value");
    }

    int date_length = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, NULL, NULL, 0, NULL);

    if (date_length == 0) {
        throw_win32("GetDateFormatEx");
    } else if (date_length < 0) {
        throw std::runtime_error("GetDateFormatEx returned a negative value");
    }

    std::wstring string(time_length + date_length, L'\0'); // Both calls allocate space for a null terminator and an extra space is needed for a space.
    int time_bytes_written = GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, 0, string.data(), time_length);

    if (time_bytes_written == 0) {
        throw_win32("GetTimeFormatEx");
    } else if (time_bytes_written != time_length) {
        throw std::runtime_error("GetTimeFormatEx wrote an unexpected number of bytes");
    }

    wchar_t *write_head = string.data() + time_bytes_written - 1;
    *write_head++ = L' ';
    int date_bytes_written = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, NULL, write_head, date_length, NULL);

    if (date_bytes_written == 0) {
        throw_win32("GetDateFormatEx");
    } else if (date_bytes_written != date_length) {
        throw std::runtime_error("GetDateFormatEx wrote an unexpected number of bytes");
    }

    return utf16_to_utf8(string);
}

std::strong_ordering operator<=>(const FILETIME &left, const FILETIME &right) {
    LONG result = CompareFileTime(&left, &right);
    if (result == -1) {
        return std::strong_ordering::less;
    } else if (result == 0) {
        return std::strong_ordering::equal;
    } else if (result == 1) {
        return std::strong_ordering::greater;
    } else {
        throw_win32("CompareFileTime");
    }
}

Handle::Handle() : handle(INVALID_HANDLE_VALUE) {}

Handle::Handle(HANDLE handle) : handle(handle) {}

Handle::Handle(Handle &&other) {
    close_handle(handle);
    handle = other.handle;
    other.handle = INVALID_HANDLE_VALUE;
}

Handle &Handle::operator=(HANDLE handle_) {
    close_handle(handle);
    handle = handle_;
    return *this;
}

Handle::~Handle() {
    close_handle(handle);
}

Handle::operator bool() const {
    return handle != INVALID_HANDLE_VALUE;
}

Handle::operator HANDLE() const {
    return handle;
}