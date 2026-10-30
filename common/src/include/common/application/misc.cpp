#include "misc.hpp"

[[nodiscard]] std::vector<std::span<const char>> read_lines(std::span<const char> buffer) {
    auto it = buffer.begin();
    std::vector<std::span<const char>> lines;

    while (it != buffer.end()) {
        auto line_beginning = it;

        while ((it != buffer.end()) && !((*it == '\r') || (*it == '\n'))) {
            ++it;
        }

        auto line_ending = it;

        if ((it != buffer.end()) && (*it == '\r')) {
            ++it;

            if ((it != buffer.end()) && (*it == '\n')) {
                ++it;
            }
        } else if ((it != buffer.end()) && (*it == '\n')) {
            ++it;
        }

        std::span<const char> line(line_beginning, line_ending);
        lines.push_back(line);
    }

    return lines;
}