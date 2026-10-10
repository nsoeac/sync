#pragma once

#include "config.hpp"

#include <common/utility.hpp>

struct Directory_Tracker {
    std::string src;
    std::string dst;

    Directory_Tracker(std::string src, std::string dst) : src(std::move(src)), dst(std::move(dst)) {}
};

template <>
struct std::formatter<Directory_Tracker> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const Directory_Tracker &dt, auto &context) const {
        return std::format_to(context.out(), "{{ src: {}, dst: {} }}", dt.src, dt.dst);
    }
};

class Build_Helper {
public:
    std::vector<Directory_Tracker> trackers;

    void add(std::string src, std::string dst) {
        Directory_Tracker tracker{ std::move(src), std::move(dst) };
        ensure_tracker_is_unique(tracker);
        std::println("Tracking:");
        std::println("\tsrc: {}", tracker.src);
        std::println("\tdst: {}", tracker.dst);
        trackers.push_back(std::move(tracker));
    }

    void check() {
        for (size_t i = 0; i < trackers.size(); i++) {
            Directory_Tracker &tracker = trackers[i];
            if (check_file_exists(tracker.src) && (get_file_type(tracker.src) == File_Type::Directory)) {
                std::span<Directory_Tracker> subsequent_trackers{ trackers.begin() + i + 1, trackers.end() };
                std::vector<File> src_files = walk_directory_for_path(tracker.src, subsequent_trackers);
                std::vector<File> dst_files = walk_directory_for_path(tracker.dst, subsequent_trackers);
            }
        }
    }
private:
    void ensure_tracker_is_unique(const Directory_Tracker &tracker) const {
        for (const Directory_Tracker &existing : trackers) {
            if ((existing.src == tracker.src) ||
                (existing.dst == tracker.dst) ||
                (existing.src == tracker.dst) ||
                (existing.dst == tracker.src)) {
                std::string error = std::format("Incompatible trackers\nFirst tracker: {}\nSecond tracker: {}", existing, tracker);
                std::println("error");
                throw std::runtime_error(error);
            }
        }
    }

    std::vector<File> walk_directory_for_path(std::string_view path, std::span<Directory_Tracker> subsequent_trackers) {
        std::vector<File> result;
        walk_directory(path, [&](File &&file) {
            std::string absolute_path = std::format("{}\\{}", path, file.relative_path);
            for (Directory_Tracker &subsequent_tracker : subsequent_trackers) {
                if (is_subpath(subsequent_tracker.src, absolute_path)) {
                    std::println("Ignoring {} because it's a subpath of {}", absolute_path, subsequent_tracker.src);
                    return;
                }

                if (is_subpath(subsequent_tracker.dst, absolute_path)) {
                    std::println("Ignoring {} because it's a subpath of {}", absolute_path, subsequent_tracker.dst);
                    return;
                }
            }

            result.push_back(std::move(file));
        });

        return result;
    }

    void checked_copy(std::string_view input_path, std::string_view output_path);
    void checked_delete(std::string_view path);
};