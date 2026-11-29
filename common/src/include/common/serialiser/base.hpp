#pragma once

#include <common/platform.hpp>
#include <common/container.hpp>
#include <common/log.hpp>

namespace detail {

#if defined(_MSC_VER)
inline constexpr char SERIALISATION_STATE_MODULE_NAME[] = "Serialisation State";
inline constexpr char DESERIALISATION_STATE_MODULE_NAME[] = "Serialisation State";
#else
inline constexpr char SERIALISATION_STATE_MODULE_NAME[] = "sync.serialisation_state";
inline constexpr char DESERIALISATION_STATE_MODULE_NAME[] = "sync.deserialisation_state";
#endif

inline constexpr Log_Level SERIALISATION_LOG_LEVEL = Log_Level::Debug;

}

template <typename T>
concept Arithmetic_Not_Bool = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

struct Serialisation_State : Module_Logger<detail::SERIALISATION_STATE_MODULE_NAME, detail::SERIALISATION_LOG_LEVEL> {
    size_t bytes_written = 0;
    std::span<std::byte> span;

    template <size_t S>
    Serialisation_State(lib::inplace_vector<std::byte, S> &inplace_vector) : span{ inplace_vector.begin(), inplace_vector.capacity() } {}

    Serialisation_State(std::span<std::byte> span);
    size_t copy(const std::byte *copy_src, size_t copy_src_remaining);
    bool complete() const;
};

struct Deserialisation_State : Module_Logger<detail::DESERIALISATION_STATE_MODULE_NAME, detail::SERIALISATION_LOG_LEVEL> {
    size_t bytes_read = 0;
    std::span<const std::byte> span;
    Deserialisation_State(std::span<const std::byte> span);
    size_t copy(std::byte *copy_dst, size_t copy_dst_remaining);
    bool complete() const;
};

template <Arithmetic_Not_Bool T>
struct Arithmetic_Serialiser {
    size_t bytes_written = 0;
    T value;

    Arithmetic_Serialiser(T value) : value(value) {}

    void write(Serialisation_State &state) {
        assert(!complete());
        const std::byte *copy_src = reinterpret_cast<std::byte *>(&value) + bytes_written;
        size_t remaining = sizeof(T) - bytes_written;
        size_t count = state.copy(copy_src, remaining);
        bytes_written += count;
    }

    bool complete() const {
        assert(bytes_written <= sizeof(T));
        return bytes_written == sizeof(T);
    }
};

template <Arithmetic_Not_Bool T>
struct Arithmetic_Deserialiser {
    size_t bytes_read = 0;
    T value = 0;

    void read(Deserialisation_State &state) {
        assert(!complete());
        std::byte *copy_dst = reinterpret_cast<std::byte *>(&value) + bytes_read;
        size_t remaining = sizeof(T) - bytes_read;
        size_t count = state.copy(copy_dst, remaining);
        bytes_read += count;
    }

    bool complete() const {
        assert(bytes_read <= sizeof(T));
        return bytes_read == sizeof(T);
    }
};

struct String_Serialiser {
    Arithmetic_Serialiser<size_t> size;
    size_t bytes_written = 0;
    std::string_view view;
    String_Serialiser(std::string_view string_view);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct String_Deserialiser {
    Arithmetic_Deserialiser<size_t> size;
    size_t bytes_read = 0;
    std::string string;

    void read(Deserialisation_State &state);
    bool complete() const;
};

enum File_Type : uint8_t {
    FILE_TYPE_FILE = 1,
    FILE_TYPE_DIRECTORY = 2,
};

// The times are all Unix timestamps.
struct Directory_Entry_Serialiser {
    Arithmetic_Serialiser<std::underlying_type_t<File_Type>> type;
    Arithmetic_Serialiser<uint64_t> last_access_time;
    Arithmetic_Serialiser<uint64_t> last_write_time;
    Arithmetic_Serialiser<uint64_t> creation_time; // We'll set this to last status change time on Linux. On Windows, this is the correct name.
    String_Serialiser name;
    Directory_Entry_Serialiser(File_Type type, uint64_t last_access_time, uint64_t last_write_time, uint64_t creation_time, std::string_view name);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct Directory_Entry_Deserialiser {
    Arithmetic_Deserialiser<std::underlying_type_t<File_Type>> type;
    Arithmetic_Deserialiser<uint64_t> last_access_time;
    Arithmetic_Deserialiser<uint64_t> last_write_time;
    Arithmetic_Deserialiser<uint64_t> creation_time;
    String_Deserialiser name;
    void read(Deserialisation_State &state);
    bool complete() const;
};

struct Directory_Entry {
    File_Type file_type;
    uint64_t last_access_time;
    uint64_t last_write_time;
    uint64_t creation_time;
    std::string name;
};

struct Directory_Deserialiser {
    String_Deserialiser path;
    std::vector<Directory_Entry_Deserialiser> entries;
    std::optional<Directory_Entry_Deserialiser> entry_opt;
    void read(Deserialisation_State &state);
    bool can_complete() const;
};

struct Directory_Serialiser_State {
    std::string path;
    String_Serialiser path_serialiser;
    std::optional<Directory_Entry_Serialiser> entry_opt;
    bool complete() const;
    Directory_Serialiser_State(std::string_view path);
protected:
    bool complete_ = false;
};

struct Directory_Serialiser_Base : Directory_Serialiser_State {
#if defined(_MSC_VER)
    w32::handle find_handle;
    WIN32_FIND_DATAW find_data{};
#else
    DIR *dir = nullptr;
#endif
    Directory_Serialiser_Base(std::string_view path);
    void next_entry();
    void close();
    ~Directory_Serialiser_Base();
};