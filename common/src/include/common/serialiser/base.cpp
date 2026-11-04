#include "base.hpp"

Directory_Serialiser_State::Directory_Serialiser_State(std::string_view path) : path{ path }, path_serialiser{ this->path } {}

Directory_Serialiser_Base::~Directory_Serialiser_Base() {
    close();
}