#include "serialiser.hpp"

Directory_Serialiser::Directory_Serialiser(std::string_view path) : path{ path } {
    dir = opendir(path.data());
    if (dir == nullptr) {
        ndk::error_linux("opendir");
    }

    next_entry();
}

Directory_Serialiser::~Directory_Serialiser() {
    close();
}

void Directory_Serialiser::write(Serialisation_State &state) {
    assert(!complete());
    while (!complete()) {
        assert(entry_opt != std::nullopt);
        Directory_Entry_Serialiser &entry = *entry_opt;
        assert(!entry.complete());
        entry.write(state);
        if (!entry.complete()) {
            return;
        } else {
            entry_opt = std::nullopt;
            next_entry();
        }
    }
}

bool Directory_Serialiser::complete() const {
    return dir == nullptr;
}

void Directory_Serialiser::next_entry() {
    assert(dir != nullptr);
    assert(entry_opt == std::nullopt);

    while (true) {
        errno = 0;
        dirent *entry = readdir(dir);

        if (entry == nullptr) {
            if (errno == 0) {
                close();
                assert(complete());
                return;
            } else {
                ndk::error_linux("readdir");
            }
        }

        bool is_file_or_directory = (entry->d_type == DT_DIR) || (entry->d_type == DT_REG);
        if (!is_file_or_directory) {
            continue;
        }

        std::string file_path = std::format("{}/{}", path, entry->d_name);
        struct stat file_data = {};
        if (stat(file_path.data(), &file_data) == -1) {
            ndk::error_linux("stat");
        }

        File_Type file_type = (entry->d_type == DT_DIR) ? FILE_TYPE_DIRECTORY : FILE_TYPE_FILE;
        assert((file_type != FILE_TYPE_FILE) || (entry->d_type == DT_REG));

        if (file_data.st_atim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_atim::tv_sec"); }
        if (file_data.st_mtim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_mtim::tv_sec"); }
        if (file_data.st_ctim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_ctim::tv_sec"); }

        entry_opt = Directory_Entry_Serialiser{
            file_type,
            static_cast<uint64_t>(file_data.st_atim.tv_sec),
            static_cast<uint64_t>(file_data.st_mtim.tv_sec),
            static_cast<uint64_t>(file_data.st_ctim.tv_sec),
            entry->d_name
        };
        break;
    }
}

void Directory_Serialiser::close() {
    assert(entry_opt == std::nullopt);
    if (dir != nullptr) {
        if (closedir(dir) != -1) {
            dir = nullptr;
        } else {
            ndk::error_linux("closedir");
        }
    }
}