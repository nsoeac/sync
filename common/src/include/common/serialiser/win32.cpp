#include "serialiser.hpp"

// TODO: Abstract the enum.
static File_Type get_windows_file_type(DWORD attributes) {
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        throw std::runtime_error("Can't get file type for invalid attributes");
    }

    if (attributes & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) {
        return static_cast<File_Type>(0);
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return FILE_TYPE_DIRECTORY;
    }

    if (attributes & FILE_ATTRIBUTE_ARCHIVE) {
        return FILE_TYPE_FILE;
    }

    return static_cast<File_Type>(0);
}

// TODO: Deduplicate with build helper.
struct File_Times {
    FILETIME creation_time{};
    FILETIME last_access_time{};
    FILETIME last_write_time{};
};

static w32::handle open_file(std::string_view path) {
    HANDLE handle = CreateFileW(utf::convert(path).data(), GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle != INVALID_HANDLE_VALUE) {
        return w32::handle{ handle };
    } else {
        throw std::runtime_error("Couldn't open file");
    }
}

static File_Times get_file_times(std::string_view path) {
    w32::handle file = open_file(path);
    File_Times ft;
    if (GetFileTime(file.base(), &ft.creation_time, &ft.last_access_time, &ft.last_write_time) != 0) {
        return ft;
    } else {
        w32::error("GetFileTime");
    }
}

static uint64_t filetime_to_unix_epoch(FILETIME filetime) {
    ULARGE_INTEGER large_integer{};
    large_integer.HighPart = filetime.dwHighDateTime;
    large_integer.LowPart = filetime.dwLowDateTime;
    uint64_t epoch = (large_integer.QuadPart - 116444736000000000LL) / 10000000LL;
    return epoch;
}

Directory_Serialiser_Base::Directory_Serialiser_Base(std::string_view path) : Directory_Serialiser_State{ path } {
    std::string query = std::format("{}\\*", path);

    {
        HANDLE first_result = FindFirstFileW(utf::convert(query).data(), &find_data);
        if (first_result != INVALID_HANDLE_VALUE) {
            find_handle = w32::handle{ first_result };
        } else {
            w32::error("FindFirstFileW");
        }
    }

    next_entry();
}

void Directory_Serialiser_Base::next_entry() {
    if (!path_serialiser.complete()) {
        throw std::logic_error("Finish writing path before getting entries");
    }

    if (!find_handle) {
        throw std::runtime_error("Can't get next entry when dir is null");
    }

    if (entry_opt != std::nullopt) {
        throw std::runtime_error("Can't get next entry when there's already an entry");
    }

    while (true) {
        if (FindNextFileW(find_handle.base(), &find_data) == 0) {
            DWORD error_code = GetLastError();
            if (error_code == ERROR_NO_MORE_FILES) {
                close();
                complete = true;
                return;
            } else {
                w32::error_code("FindNextFileW", error_code);
            }
        }

        File_Type file_type = get_windows_file_type(find_data.dwFileAttributes);
        if (!static_cast<std::underlying_type_t<File_Type>>(file_type)) {
            continue;
        }

        std::string file_name = utf::convert(find_data.cFileName);
        std::string file_path = std::format("{}/{}", path_serialiser.view, file_name);
        File_Times file_times = get_file_times(file_path);
        if (file_times.creation_time.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (creation time)"); }
        if (file_times.last_access_time.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (last access time)"); }
        if (file_times.last_write_time.dwHighDateTime < 0) { throw std::runtime_error("Negative file time (last write time)"); }

        this->entry_opt = Directory_Entry_Serialiser{
            file_type,
            filetime_to_unix_epoch(file_times.creation_time),
            filetime_to_unix_epoch(file_times.last_access_time),
            filetime_to_unix_epoch(file_times.last_write_time),
            file_name,
        };
        break;
    }
}

void Directory_Serialiser_Base::close() {
    if (entry_opt != std::nullopt) {
        throw std::runtime_error("Shouldn't close directory serialiser while an entry is in progress");
    }

    find_handle.~handle();
}