#include "serialiser.hpp"

Directory_Serialiser_Base::Directory_Serialiser_Base(std::string_view path) : Directory_Serialiser_State{ path } {
    dir = opendir(path.data());

    if (dir == nullptr) {
        ndk::error("opendir");
    }

    next_entry();
}

void Directory_Serialiser_Base::next_entry() {
    if (!path_serialiser.complete()) {
        throw std::logic_error("Finish writing path before getting entries");
    }

    if (dir == nullptr) {
        throw std::runtime_error("Can't get next entry when dir is null");
    }

    if (entry_opt != std::nullopt) {
        throw std::runtime_error("Can't get next entry when there's already an entry");
    }

    while (true) {
        errno = 0;
        dirent *entry = readdir(dir);

        if (entry == nullptr) {
            if (errno == 0) {
                close();
                complete = true;
                return;
            } else {
                ndk::error("readdir");
            }
        }

        bool is_file_or_directory = (entry->d_type == DT_DIR) || (entry->d_type == DT_REG);
        if (!is_file_or_directory) {
            continue;
        }

        std::string file_path = std::format("{}/{}", path, entry->d_name);
        struct stat file_data = {};
        if (stat(file_path.data(), &file_data) == -1) {
            ndk::error("stat");
        }

        File_Type file_type = (entry->d_type == DT_DIR) ? FILE_TYPE_DIRECTORY : FILE_TYPE_FILE;
        assert((file_type != FILE_TYPE_FILE) || (entry->d_type == DT_REG));

        if (file_data.st_atim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_atim::tv_sec"); }
        if (file_data.st_mtim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_mtim::tv_sec"); }
        if (file_data.st_ctim.tv_sec < 0) { throw std::runtime_error("Negative stat::st_ctim::tv_sec"); }

        this->entry_opt = Directory_Entry_Serialiser{
            file_type,
            static_cast<uint64_t>(file_data.st_atim.tv_sec),
            static_cast<uint64_t>(file_data.st_mtim.tv_sec),
            static_cast<uint64_t>(file_data.st_ctim.tv_sec),
            entry->d_name
        };
        break;
    }
}

void Directory_Serialiser_Base::close() {
    if (entry_opt != std::nullopt) {
        throw std::runtime_error("Shouldn't close directory serialiser while an entry is in progress");
    }

    if (dir != nullptr) {
        if (closedir(dir) != -1) {
            dir = nullptr;
        } else {
            ndk::error("closedir");
        }
    }
}