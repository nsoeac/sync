#pragma once

#include "win32.hpp"

template <typename U>
U cast(const auto &value) {
    U casted = static_cast<U>(value);

    if (casted != value) {
        throw std::runtime_error("Cast produced a different value");
    }

    return casted;
}

enum class File_Type {
    File,
    Directory,
    Other,
};

struct File {
    std::string relative_path;
    FILETIME creation_time = {};
    FILETIME last_access_time = {};
    FILETIME last_write_time = {};
};

std::string_view get_file_type_string(File_Type file_type);
bool is_directory_navigation_node(WIN32_FIND_DATAW &find_data);
bool is_wsl_path(std::string_view path);
File_Type get_wsl_file_type(WIN32_FIND_DATAW &find_data);
File_Type get_windows_file_type(WIN32_FIND_DATAW &find_data);
File_Type get_wsl_file_type(DWORD attributes);
File_Type get_windows_file_type(DWORD attributes);
inline File_Type get_file_type(bool is_wsl_path, WIN32_FIND_DATAW &find_data) {
    if (is_wsl_path) {
        return get_wsl_file_type(find_data);
    } else {
        return get_windows_file_type(find_data);
    }
}
inline File_Type get_file_type(std::string_view path) {
    DWORD attributes = get_file_attributes(path);
    if (is_wsl_path(path)) {
        return get_wsl_file_type(attributes);
    } else {
        return get_windows_file_type(attributes);
    }
}
std::string_view to_string_view(std::span<char> span);
std::span<char> trim_whitespace(std::span<char> span);
bool is_subpath(std::string_view path, std::string_view subpath);
std::string_view get_directory_path(std::string_view file_path);

template <typename T>
    requires requires(T action, WIN32_FIND_DATAW &find_data) {
        { action(find_data) } -> std::same_as<void>;
    }
void for_each_item_in_directory(std::string_view directory_path, T action) {
    std::string query = std::format("{}\\*", directory_path);
    WIN32_FIND_DATAW find_data = {};
    HANDLE find_handle = FindFirstFileW(utf::convert(query).data(), &find_data);

    if (find_handle == INVALID_HANDLE_VALUE) {
        w32::error("FindFirstFileW");
    }

    while (true) {
        action(find_data);

        if (FindNextFileW(find_handle, &find_data) == 0) {
            DWORD error_code = GetLastError();
            if (error_code == ERROR_NO_MORE_FILES) {
                break;
            } else {
                w32::error_code("FindNextFileW", error_code);
            }
        }
    }

    if (FindClose(find_handle) == 0) {
        w32::error("FindClose");
    }
}

inline File create_file(WIN32_FIND_DATAW &find_data, std::string_view base_path, std::string_view file_path) {
    std::string relative_file_path{ file_path.begin() + base_path.size() + 1, file_path.end() }; // The + 1 is to skip the backward slash.
    File file;
    file.relative_path = std::move(relative_file_path);
    file.creation_time = find_data.ftCreationTime;
    file.last_access_time = find_data.ftLastAccessTime;
    file.last_write_time = find_data.ftLastWriteTime;
    return file;
}

template <typename T>
    requires requires(T action, File file) {
        { action(std::move(file)) } -> std::same_as<void>;
    }
void walk_directory(std::string_view base_path, T action) {
    bool wsl_path = is_wsl_path(base_path);
    std::vector<std::string> pending_paths{ std::string(base_path) };

    while (!pending_paths.empty()) {
        std::string directory_path = std::move(pending_paths.back());
        pending_paths.pop_back();

        for_each_item_in_directory(directory_path, [&, action](WIN32_FIND_DATAW &find_data) {
            File_Type file_type = get_file_type(wsl_path, find_data);
            std::string file_name = utf::convert(find_data.cFileName);
            std::string file_path = std::format("{}\\{}", directory_path, file_name);
            switch (file_type) {
            case File_Type::File: std::println("File: {}", file_path); break;
            case File_Type::Directory: std::println("Directory: {}", file_path); break;
            case File_Type::Other: std::println("Other: {}", file_path); break;
            default: throw std::runtime_error(std::format("Invalid file: {}", file_path));
            }

            if (file_type == File_Type::File) {
                File file = create_file(find_data, base_path, file_path);
                action(std::move(file));
            } else if (file_type == File_Type::Directory) {
                pending_paths.push_back(std::move(file_path));
            }
        });
    }
}

struct Periodic_Timer {
    template <typename T, typename U>
    static Periodic_Timer create(std::chrono::duration<T, U> period) {
        LONG period_ms_intervals = cast<LONG>(std::chrono::duration_cast<std::chrono::milliseconds>(period).count());
        LONGLONG period_100ns_intervals = to_100ns_intervals(period);
        return Periodic_Timer{ period_ms_intervals, period_100ns_intervals };
    }

    void wait() {
        if (SetWaitableTimer(timer.handle(), &due_time, period, NULL, NULL, FALSE) == 0) {
            w32::error("SetWaitableTimer");
        }

        DWORD wait_result = WaitForSingleObject(timer.handle(), INFINITE);

        if (wait_result == WAIT_OBJECT_0) {
            return;
        } else if (wait_result != WAIT_FAILED) {
            throw std::runtime_error("Unexpected wait result");
        } else {
            w32::error("WaitForSingleObject");
        }
    }
private:
    w32::Handle timer;
    LARGE_INTEGER due_time = {};
    LONG period = 0;

    Periodic_Timer(LONG period, LONGLONG first_period) :
        period(period),
        due_time({ .QuadPart = -first_period }) {
        if (timer = CreateWaitableTimerW(NULL, TRUE, NULL); timer.handle() == NULL) {
            w32::error("CreateWaitableTimerW");
        }
    }
};