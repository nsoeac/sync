#pragma once

bool check_file_exists(std::string_view path);
bool check_directory_exists(std::string_view path);
[[nodiscard]] std::vector<std::byte> read_file(std::string_view path);
void create_directory(std::string_view path);
void copy_file(std::string_view from, std::string_view to);
DWORD get_file_attributes(std::string_view path);
w32::handle open_file(std::string_view path);

std::string filetime_to_string(FILETIME &file_time);
std::strong_ordering operator<=>(const FILETIME &left, const FILETIME &right);

template <typename T, typename U>
constexpr LONGLONG to_100ns_intervals(std::chrono::duration<T, U> duration) {
    LONGLONG timer_period = static_cast<LONGLONG>(std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count() / 100);
    return timer_period;
}