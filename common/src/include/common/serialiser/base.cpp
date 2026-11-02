#include "base.hpp"

Directory_Serialiser_State::Directory_Serialiser_State(std::string_view path) : path{ path }, path_serialiser{ this->path } {}

Directory_Serialiser::Directory_Serialiser(std::string_view path) : Directory_Serialiser_Base{ path } {}

Directory_Serialiser_Base::~Directory_Serialiser_Base() {
    close();
}

void Directory_Serialiser::write(Serialisation_State &state) {
    if (complete) {
        throw std::runtime_error("Can't write from directory serialiser while complete");
    }

    if (!path_serialiser.complete()) {
        path_serialiser.write(state);

        if (!path_serialiser.complete()) {
            return;
        }
    }

    while (!complete) {
        if (entry_opt == std::nullopt) {
            throw std::logic_error("Invalid state");
        }

        Directory_Entry_Serialiser &entry = *entry_opt;

        if (entry.complete()) {
            throw std::logic_error("Entry already completed");
        }

        entry.write(state);

        if (!entry.complete()) {
            return;
        } else {
            entry_opt = std::nullopt;
            next_entry();
        }
    }
}