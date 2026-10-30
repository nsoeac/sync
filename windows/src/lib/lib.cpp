#include "lib.hpp"

std::vector<char>::iterator find_next_line_ending(std::vector<char> &buffer, std::vector<char>::iterator it) {
    bool non_line_ending_read = false;

    while (it != buffer.end()) {
        if ((*it == '\n') || (*it == '\r')) {
            if (non_line_ending_read) {
                return it;
            }
        } else {
            if (!non_line_ending_read) {
                non_line_ending_read = true;
            }
        }

        ++it;
    }

    return it;
}

std::vector<std::byte> read_file(std::string_view filepath) {
    std::ifstream stream(filepath.data(), std::ios::in | std::ios::binary | std::ios::ate);
    auto size = stream.tellg();
    assert(size != -1);
    stream.seekg(0);
    std::vector<std::byte> buffer(size);
    stream.read(reinterpret_cast<char *>(buffer.data()), size);
    stream.close();
    return buffer;
}

std::string_view get_extension(std::string_view path) {
    std::string_view::iterator after_period = std::ranges::find(std::ranges::reverse_view{ path }, '.').base();
    if (after_period == path.end()) {
        return {};
    }

    return { after_period, path.end() };
}