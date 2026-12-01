#include "serialiser.hpp"

Directory_Serialiser::Directory_Serialiser(Directory_Listing &&directory_listing) :
    directory_listing{ std::move(directory_listing) },
    path_serialiser{ this->directory_listing.path } {
    if (!this->directory_listing.entries.empty()) {
        entry_opt.emplace(this->directory_listing.entries[0]);
    }
}

bool Directory_Serialiser::complete() const {
    assert(entries_written <= directory_listing.entries.size());
    return entries_written == directory_listing.entries.size() && path_serialiser.complete();
}

void Directory_Serialiser::write(Serialisation_State &state) {
    if (complete()) {
        throw std::runtime_error("Can't write from directory serialiser while complete");
    }

    if (!path_serialiser.complete()) {
        path_serialiser.write(state);

        if (!path_serialiser.complete() || state.complete()) {
            return;
        }
    }

    while (!complete()) {
        assert(entry_opt.has_value());
        Directory_Entry_Serialiser &entry = entry_opt.value();
        assert(!entry.complete());

        entry.write(state);

        if (entry.complete()) {
            ++entries_written;
            if (entries_written < directory_listing.entries.size()) {
                entry_opt.emplace(directory_listing.entries[entries_written]);
            }

            if (state.complete()) {
                return;
            }
        } else {
            return;
        }
    }
}

Serialisation_State::Serialisation_State(std::span<std::byte> span) : span(span) {}

size_t Serialisation_State::copy(const std::byte *copy_src, size_t copy_src_remaining) {
    assert(!complete());
    size_t span_remaining = span.size() - bytes_written;
    size_t count = std::min(copy_src_remaining, span_remaining);
    std::byte *copy_dst = span.data() + bytes_written;

    print_verbose("Serialising {} bytes of data", count);

    std::memcpy(copy_dst, copy_src, count);
    bytes_written += count;
    return count;
}

bool Serialisation_State::complete() const {
    assert(bytes_written <= span.size());
    return bytes_written == span.size();
}

Deserialisation_State::Deserialisation_State(std::span<const std::byte> span) : span(span) {}

size_t Deserialisation_State::copy(std::byte *copy_dst, size_t copy_dst_remaining) {
    assert(!complete());
    size_t span_remaining = span.size() - bytes_read;
    size_t count = std::min(copy_dst_remaining, span_remaining);
    const std::byte *copy_src = span.data() + bytes_read;

    print_verbose("Deserialising {} bytes of data", count);

    std::memcpy(copy_dst, copy_src, count);
    bytes_read += count;
    return count;
}

bool Deserialisation_State::complete() const {
    assert(bytes_read <= span.size());
    return bytes_read == span.size();
}

String_Serialiser::String_Serialiser(std::string_view string_view) : size(string_view.size()), view(string_view) {}

void String_Serialiser::write(Serialisation_State &state) {
    assert(!complete());

    if (!size.complete()) {
        size.write(state);
        if (size.complete()) {
            print_verbose("Serialised string size: {} bytes", size.value);
        } else {
            return;
        }
    }

    if (state.complete()) return;

    const std::byte *copy_src = reinterpret_cast<const std::byte *>(view.data()) + bytes_written;
    size_t remaining = view.size() - bytes_written;
    size_t count = state.copy(copy_src, remaining);
    bytes_written += count;

    if (complete()) {
        print_verbose("Serialised string: {}", view);
    }
}

bool String_Serialiser::complete() const {
    assert(bytes_written <= view.size());

    if (!size.complete()) {
        return false;
    }

    return bytes_written == view.size();
}

void String_Deserialiser::read(Deserialisation_State &state) {
    assert(!complete());

    if (!size.complete()) {
        size.read(state);
        if (size.complete()) {
            print_verbose("Deserialised string size: {} bytes", size.value);
            string.resize(size.value);
        } else {
            return;
        }
    }

    if (state.complete()) return;

    std::byte *copy_dst = reinterpret_cast<std::byte *>(string.data()) + bytes_read;
    size_t remaining = size.value - bytes_read;
    size_t count = state.copy(copy_dst, remaining);
    bytes_read += count;

    if (complete()) {
        print_verbose("Deserialised string: {}", string);
    }
}

bool String_Deserialiser::complete() const {
    if (!size.complete()) {
        return false;
    }
    assert(bytes_read <= size.value);
    return bytes_read == size.value;
}

Directory_Entry_Serialiser::Directory_Entry_Serialiser(const Directory_Entry &entry) :
    type{ static_cast<std::underlying_type_t<File_Type>>(entry.file_type) },
    last_access_time{ entry.last_access_time },
    last_write_time{ entry.last_write_time },
    creation_time{ entry.creation_time },
    name{ entry.name } {}

void Directory_Entry_Serialiser::write(Serialisation_State &state) {
    assert(!complete());

    if (!type.complete()) type.write(state);
    if (!type.complete()) return;
    if (state.complete()) return;
    if (!last_access_time.complete()) last_access_time.write(state);
    if (!last_access_time.complete()) return;
    if (state.complete()) return;
    if (!last_write_time.complete()) last_write_time.write(state);
    if (!last_write_time.complete()) return;
    if (state.complete()) return;
    if (!creation_time.complete()) creation_time.write(state);
    if (!creation_time.complete()) return;
    if (state.complete()) return;
    name.write(state);

    if (complete()) {
        print_verbose("Serialised directory entry: {}", name.view);
    }
}

bool Directory_Entry_Serialiser::complete() const {
    return type.complete() && last_access_time.complete() && last_write_time.complete() && creation_time.complete() && name.complete();
}

void Directory_Entry_Deserialiser::read(Deserialisation_State &state) {
    assert(!complete());

    if (!type.complete()) type.read(state);
    if (!type.complete()) return;
    if (state.complete()) return;
    if (!last_access_time.complete()) last_access_time.read(state);
    if (!last_access_time.complete()) return;
    if (state.complete()) return;
    if (!last_write_time.complete()) last_write_time.read(state);
    if (!last_write_time.complete()) return;
    if (state.complete()) return;
    if (!creation_time.complete()) creation_time.read(state);
    if (!creation_time.complete()) return;
    if (state.complete()) return;
    name.read(state);

    if (complete()) {
        print_verbose("Deserialised directory entry: {}", name.string);
    }
}

bool Directory_Entry_Deserialiser::complete() const {
    return type.complete() && last_access_time.complete() && last_write_time.complete() && creation_time.complete() && name.complete();
}

void Directory_Deserialiser::read(Deserialisation_State &state) {
    if (!path.complete()) {
        path.read(state);
        if (!path.complete()) {
            return;
        }
    }

    while (!state.complete()) {
        if (entry_opt == std::nullopt) {
            entry_opt = Directory_Entry_Deserialiser{};
        }

        Directory_Entry_Deserialiser &entry = *entry_opt;
        entry.read(state);
        if (entry.complete()) {
            entries.push_back(std::move(entry));
            entry_opt = std::nullopt;
        }
    }
}

bool Directory_Deserialiser::can_complete() const {
    return entry_opt == std::nullopt;
}

[[nodiscard]] Deserialised_Directory get_deserialised_directory(Directory_Deserialiser &&deserialiser) {
    Deserialised_Directory result;
    result.entries.reserve(deserialiser.entries.size());
    result.path = std::move(deserialiser.path.string);
    for (Directory_Entry_Deserialiser &entry_deserialiser : deserialiser.entries) {
        result.entries.push_back(get_directory_entry(std::move(entry_deserialiser)));
    }
    return result;
}

[[nodiscard]] std::vector<Directory_Entry> get_directory_entries(Directory_Deserialiser &&deserialiser) {
    std::vector<Directory_Entry> result{ deserialiser.entries.size() };
    for (size_t i = 0; i < deserialiser.entries.size(); i++) {
        result[i] = get_directory_entry(std::move(deserialiser.entries[i]));
    }
    return result;
}

[[nodiscard]] Directory_Entry get_directory_entry(Directory_Entry_Deserialiser &&deserialiser) {
    if (!deserialiser.complete()) {
        throw std::logic_error("Attempted to deserialise an incomplete directory entry");
    }

    Directory_Entry entry;
    entry.file_type = static_cast<File_Type>(deserialiser.type.value);
    entry.last_access_time = deserialiser.last_access_time.value;
    entry.last_write_time = deserialiser.last_write_time.value;
    entry.creation_time = deserialiser.creation_time.value;
    entry.name = std::move(deserialiser.name.string);
    return entry;
}