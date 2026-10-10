#pragma once

[[nodiscard]] std::vector<std::string> read_lines(std::span<const char> buffer);
[[nodiscard]] std::string get_media_type_mode_string(uint32_t mode);
[[nodiscard]] std::string stringify_siocgifflags(unsigned flags);

template<typename T, typename U>
timespec get_timespec(std::chrono::duration<T, U> duration) {
    timespec ts = {};
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(duration);
    auto s = std::chrono::duration_cast<std::chrono::seconds>(duration);
    auto ns_only = ns - std::chrono::duration_cast<std::chrono::nanoseconds>(s);
    ts.tv_sec = s.count();
    ts.tv_nsec = ns_only.count();
    return ts;
}