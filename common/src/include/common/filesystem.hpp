#pragma once

enum class File_Type : uint8_t {
    Other = 0,
    File = 1,
    Directory = 2,
};

struct Directory_Entry {
    uint64_t creation_time;
    uint64_t last_access_time;
    uint64_t last_write_time;
    std::string name;
    File_Type file_type;
};

struct Directory_Listing {
    std::string path;
    std::vector<Directory_Entry> entries;
};

Directory_Listing get_directory_listing(std::string path);