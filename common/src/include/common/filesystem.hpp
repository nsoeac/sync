#pragma once

#include <common/log.hpp>

namespace serialisation {

template <typename... Ts>
void print(const std::format_string<Ts...> &format_string, Ts &&...arguments) {
    std::ignore = format_string;
    ((std::ignore = arguments), ...);
    // Logger<"Serialisation", Log_Level::Verbose>::print_debug(format_string, std::forward<Ts>(arguments)...);
}

}

#include <common/serialisation.hpp>

enum class File_Type : uint8_t {
    Other = 0,
    File = 1,
    Directory = 2,
};

#define DIRECTORY_ENTRY_FIELDS(NAME, X) \
    X(NAME, uint64_t, creation_time)    \
    X(NAME, uint64_t, last_access_time) \
    X(NAME, uint64_t, last_write_time)  \
    X(NAME, File_Type, file_type)       \
    X(NAME, std::string, name)

SERIALISABLE_STRUCT(Directory_Entry, DIRECTORY_ENTRY_FIELDS)

#define DIRECTORY_LISTING_FIELDS(NAME, X) \
    X(NAME, std::string, path)            \
    X(NAME, std::vector<Serialisable_Directory_Entry>, entries)

SERIALISABLE_STRUCT(Directory_Listing, DIRECTORY_LISTING_FIELDS)

using Error_Message = std::string;
using Directory_Listing_Result = std::variant<Serialisable_Directory_Listing, Error_Message>;
Directory_Listing_Result get_directory_listing(std::string_view path);