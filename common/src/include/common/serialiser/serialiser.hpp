#pragma once

#include <common/platform.hpp>
#include <common/container.hpp>
#include <common/log.hpp>
#include <common/filesystem.hpp>
#include <common/meta.hpp>

// TODO: UNUSED RIGHT NOW.
namespace new_serialisation {

template <typename T>
struct integral_type {
    T value;
    uint8_t bytes_read = 0;
};

struct buffer_type {
    integral_type<uint64_t> length;
    std::vector<std::byte> buffer;
};

template <typename T>
struct map_to_type;

template <>
struct map_to_type<std::string> {
    using type = buffer_type;
};

template <typename T>
    requires(std::is_integral_v<T> && !std::is_same_v<T, bool>)
struct map_to_type<T> {
    using type = integral_type<T>;
};

template <typename T>
    requires std::is_enum_v<T>
struct map_to_type<T> {
    using type = integral_type<std::underlying_type_t<T>>;
};

template <typename Target, typename... Ts>
    requires std::constructible_from<Target, Ts...>
struct Tuple_Helper {
    using type = std::tuple<Ts...>;
    using mapped = std::tuple<map_to_type<Ts>...>;
};

template <typename T, size_t N>
struct type_count {
    using type = T;
    static constexpr size_t count = N;
};

template <typename T, typename... Ts>
consteval auto append_to_pack(T, lib::pack<Ts...>) {
    return lib::pack<T, Ts...>{};
}

// TODO: Using this we can read all the uint64_ts in one go, for example.
template <typename Stack, typename T, size_t N, typename U, typename... Ts>
consteval auto get_tuple_of_type_counts_inner(Stack stack, type_count<T, N> top, std::tuple<U, Ts...>) {
    if constexpr (lib::pack_size<Ts...> != 0) {
        using next_type = std::tuple<Ts...>;
        if constexpr (std::same_as<T, U>) {
            return get_tuple_of_type_counts_inner(stack, type_count<T, N + 1>{}, next_type{});
        } else {
            return get_tuple_of_type_counts_inner(append_to_pack(top, stack), type_count<U, 1>{}, next_type{});
        }
    } else {
        if constexpr (std::same_as<T, U>) {
            return append_to_pack(type_count<T, N + 1>{}, stack);
        } else {
            return append_to_pack(top, stack);
        }
    }
}

template <typename T, typename... Ts>
consteval auto get_tuple_of_type_counts(std::tuple<T, Ts...>) {
    return get_tuple_of_type_counts_inner(lib::pack<std::monostate>{}, type_count<T, 1>{}, std::tuple<Ts...>{});
}

using Directory_Entry_Schema = Tuple_Helper<Directory_Entry, uint64_t, uint64_t, uint64_t, std::string, File_Type>;
using Directory_Entry_Output = Directory_Entry_Schema::type;
using Directory_Entry_State = Directory_Entry_Schema::mapped;

// MAYBE DON'T USE THIS - if it's possible to pack everything back into the types in Directory_Entry_Schema then we can pass into the constructor and all is well.
template <typename T, typename C, T C::*Pointer_To_Member>
struct field {
    static constexpr T C::*pointer_to_member = Pointer_To_Member;
};

using Alternative_Directory_Entry_Schema = std::tuple<
    field<uint64_t, Directory_Entry, &Directory_Entry::last_access_time>,
    field<uint64_t, Directory_Entry, &Directory_Entry::last_write_time>,
    field<uint64_t, Directory_Entry, &Directory_Entry::creation_time>,
    field<std::string, Directory_Entry, &Directory_Entry::name>,
    field<File_Type, Directory_Entry, &Directory_Entry::file_type>>;

using fourth_type = std::remove_cvref_t<decltype(std::get<3>(std::declval<Directory_Entry_State>()))>;
using fourth_type_mapped = fourth_type::type;
static_assert(std::is_same_v<fourth_type_mapped, buffer_type>);

}

template <typename T>
concept Arithmetic_Not_Bool = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

struct Serialisation_State : Logger<"Serialisation State", Log_Level::Debug> {
    size_t bytes_written = 0;
    std::span<std::byte> span;

    template <size_t S>
    Serialisation_State(lib::inplace_vector<std::byte, S> &inplace_vector) : span{ inplace_vector.begin(), inplace_vector.capacity() } {}

    Serialisation_State(std::span<std::byte> span);
    size_t copy(const std::byte *copy_src, size_t copy_src_remaining);
    bool complete() const;
};

struct Deserialisation_State : Logger<"Deserialisation State", Log_Level::Debug> {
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

struct String_Serialiser : Logger<"String Serialiser", Log_Level::Debug> {
    Arithmetic_Serialiser<size_t> size;
    size_t bytes_written = 0;
    std::string_view view;
    String_Serialiser(std::string_view string_view);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct String_Deserialiser : Logger<"String Deserialiser", Log_Level::Debug> {
    Arithmetic_Deserialiser<size_t> size;
    size_t bytes_read = 0;
    std::string string;

    void read(Deserialisation_State &state);
    bool complete() const;
};

// The times are all Unix timestamps.
struct Directory_Entry_Serialiser : Logger<"Directory Entry Serialiser", Log_Level::Debug> {
    Arithmetic_Serialiser<std::underlying_type_t<File_Type>> type;
    Arithmetic_Serialiser<uint64_t> last_access_time;
    Arithmetic_Serialiser<uint64_t> last_write_time;
    Arithmetic_Serialiser<uint64_t> creation_time; // We'll set this to last status change time on Linux. On Windows, this is the correct name.
    String_Serialiser name;
    Directory_Entry_Serialiser(const Directory_Entry &entry);
    void write(Serialisation_State &state);
    bool complete() const;
};

struct Directory_Entry_Deserialiser : Logger<"Directory Entry Deserialiser", Log_Level::Debug> {
    Arithmetic_Deserialiser<std::underlying_type_t<File_Type>> type;
    Arithmetic_Deserialiser<uint64_t> last_access_time;
    Arithmetic_Deserialiser<uint64_t> last_write_time;
    Arithmetic_Deserialiser<uint64_t> creation_time;
    String_Deserialiser name;
    void read(Deserialisation_State &state);
    bool complete() const;
};

struct Directory_Deserialiser {
    String_Deserialiser path;
    std::vector<Directory_Entry_Deserialiser> entries;
    std::optional<Directory_Entry_Deserialiser> entry_opt;
    void read(Deserialisation_State &state);
    bool can_complete() const;
};

struct Directory_Serialiser {
    Directory_Listing directory_listing;
    String_Serialiser path_serialiser;
    std::optional<Directory_Entry_Serialiser> entry_opt;
    bool complete() const;
    void write(Serialisation_State &state);
    Directory_Serialiser(Directory_Listing &&directory_listing);
private:
    size_t entries_written = 0;
};

struct Deserialised_Directory {
    std::string path;
    std::vector<Directory_Entry> entries;
};

[[nodiscard]] Deserialised_Directory get_deserialised_directory(Directory_Deserialiser &&deserialiser);
[[nodiscard]] std::vector<Directory_Entry> get_directory_entries(Directory_Deserialiser &&deserialiser);
[[nodiscard]] Directory_Entry get_directory_entry(Directory_Entry_Deserialiser &&deserialiser);