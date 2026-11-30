#pragma once

namespace lib {

inline constexpr size_t PACKET_SIZE = 1'384;

namespace mm {

namespace Inbound {
struct Stream;
}

struct Message_Manager;

using Message_ID = uint64_t;
using Packet_Index = uint64_t;

enum class Message_Type : uint64_t {
    Null,
    Application_Data,
    Acknowledgement, // Bursts only.
    Request_Missing_Packets,
    Application_Stream,
    Acknowledgement_Stream,
};

struct Message_Info {
    Message_ID index = 0;
    Message_Type type = Message_Type::Null;
};

struct Packet_Header {
    Message_Info message;
    Packet_Index packet_index = 0;
    uint64_t packet_count = 0;
};

static constexpr size_t PAYLOAD_SIZE = PACKET_SIZE - sizeof(Packet_Header);
static_assert(sizeof(Packet_Header) == 32);

}

}

enum File_Type : uint8_t {
    FILE_TYPE_FILE = 1,
    FILE_TYPE_DIRECTORY = 2,
};

struct Directory_Entry {
    File_Type file_type;
    uint64_t last_access_time;
    uint64_t last_write_time;
    uint64_t creation_time;
    std::string name;
};