#include "win32.hpp"

#include <shlobj.h>

#include <print>

DWORD get_file_attributes(std::string_view path) {
    DWORD attributes = GetFileAttributesW(utf::convert(path).data());
    return attributes;
}

bool check_file_exists(std::string_view path) {
    return get_file_attributes(path) != INVALID_FILE_ATTRIBUTES;
}

w32::Handle open_file(std::string_view path) {
    w32::Handle file = CreateFileW(utf::convert(path).data(), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file.handle() != INVALID_HANDLE_VALUE) {
        return file;
    } else {
        throw std::runtime_error("Couldn't open file");
    }
}

bool check_directory_exists(std::string_view path) {
    w32::Handle file = CreateFileW(utf::convert(path).data(), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (file.handle() != INVALID_HANDLE_VALUE) {
        return true;
    } else {
        return false;
    }
}

[[nodiscard]] std::vector<std::byte> read_file(std::string_view path) {
    w32::Handle file = CreateFileW(utf::convert(path).data(), GENERIC_READ, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    if (file.handle() == INVALID_HANDLE_VALUE) {
        w32::error("CreateFileW");
    }

    LARGE_INTEGER file_size = {};

    if (GetFileSizeEx(file.handle(), &file_size) == 0) {
        w32::error("GetFileSizeEx");
    }

    if (file_size.QuadPart < 0) {
        throw std::runtime_error("Negative file size");
    } else if (file_size.QuadPart > std::numeric_limits<DWORD>::max()) {
        throw std::runtime_error("Oversized file"); // TODO: If this is ever used for files larger than the max for DWORD ReadFile needs to be called in a loop or something else has to be used.
    }

    std::vector<std::byte> contents{ static_cast<size_t>(file_size.QuadPart) };
    DWORD bytes_read = 0;

    if (ReadFile(file.handle(), contents.data(), static_cast<DWORD>(contents.size()), &bytes_read, NULL) == FALSE) {
        w32::error("ReadFile");
    }

    if (bytes_read != file_size.QuadPart) {
        throw std::runtime_error("Bytes read is not the same as the file size");
    }

    return contents;
}

void create_directory(std::string_view path) {
    if (path.size() >= 247) {
        throw std::runtime_error("Path is too long for SHCreateDirectoryExW");
    }

    if (int result = SHCreateDirectoryExW(NULL, utf::convert(path).data(), NULL); result != ERROR_SUCCESS) {
        if (result != ERROR_ALREADY_EXISTS) {
            w32::error("SHCreateDirectoryExW");
        }
    }
}

void copy_file(std::string_view from, std::string_view to) {
    if (CopyFileW(utf::convert(from).data(), utf::convert(to).data(), FALSE) == 0) {
        w32::error("CopyFileW");
    }
}

std::string filetime_to_string(FILETIME &file_time) {
    SYSTEMTIME system_time = {};

    if (FileTimeToSystemTime(&file_time, &system_time) == 0) {
        w32::error("FileTimeToSystemTime");
    }

    int time_length = GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, 0, NULL, 0);

    if (time_length == 0) {
        w32::error("GetTimeFormatEx");
    } else if (time_length < 0) {
        throw std::runtime_error("GetTimeFormatEx returned a negative value");
    }

    int date_length = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, NULL, NULL, 0, NULL);

    if (date_length == 0) {
        w32::error("GetDateFormatEx");
    } else if (date_length < 0) {
        throw std::runtime_error("GetDateFormatEx returned a negative value");
    }

    std::wstring string(time_length + date_length, L'\0'); // Both calls allocate space for a null terminator and an extra space is needed for a space.
    int time_bytes_written = GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, 0, string.data(), time_length);

    if (time_bytes_written == 0) {
        w32::error("GetTimeFormatEx");
    } else if (time_bytes_written != time_length) {
        throw std::runtime_error("GetTimeFormatEx wrote an unexpected number of bytes");
    }

    wchar_t *write_head = string.data() + time_bytes_written - 1;
    *write_head++ = L' ';
    int date_bytes_written = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &system_time, NULL, write_head, date_length, NULL);

    if (date_bytes_written == 0) {
        w32::error("GetDateFormatEx");
    } else if (date_bytes_written != date_length) {
        throw std::runtime_error("GetDateFormatEx wrote an unexpected number of bytes");
    }

    return utf::convert(string);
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
        w32::error("CompareFileTime");
    }
}