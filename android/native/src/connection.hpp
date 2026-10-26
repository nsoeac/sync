#pragma once

#include "declaration.hpp"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-designated-field-initializers"
static constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
#pragma clang diagnostic pop

struct Receive_From_Resources {
    sockaddr_in address = {};
    int bytes_received = -1;
    socklen_t address_length = sizeof(address);
    std::vector<std::byte> buffer;

    Receive_From_Resources(size_t size) : buffer(size), size(size) {}

    void reset() {
        bytes_received = -1;
        address = {};
        address_length = sizeof(address);
        buffer.clear();
        buffer.resize(size);
    }
private:
    size_t size = -1;
};

struct Broadcast {
    uint16_t port = 0; // In host byte-order.
    uint16_t mtu = 0;

    Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Broadcast));
    }

    Broadcast(uint16_t port, uint16_t mtu) : port(port), mtu(mtu) {}
};

inline bool is_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Broadcast);
}

struct Handshake_Broadcast {
    uint16_t port;
    uint16_t mtu;
    uint8_t address[4];

    Handshake_Broadcast(std::span<const std::byte> buffer) {
        assert(buffer.size() == sizeof(Handshake_Broadcast));
        std::memcpy(this, buffer.data(), sizeof(Handshake_Broadcast));
    }

    Handshake_Broadcast(uint16_t port, uint16_t mtu, in_addr_t address) : port(port), mtu(mtu) {
        assert(sizeof(this->address) == sizeof(address));
        std::memcpy(this->address, &address, sizeof(address));
    }

    Handshake_Broadcast(uint16_t port, uint16_t mtu, uint8_t octet_1, uint8_t octet_2, uint8_t octet_3, uint8_t octet_4) : port(port), mtu(mtu), address{ octet_1, octet_2, octet_3, octet_4 } {}
};

inline bool is_handshake_broadcast(std::span<const std::byte> buffer) {
    return buffer.size() == sizeof(Handshake_Broadcast);
}

struct Acknowledgement_Packet {
    uint8_t acknowledgement = 1;
};

inline bool is_acknowledgement_packet(std::span<const std::byte> buffer) {
    return (buffer.size() == sizeof(Acknowledgement_Packet)) && (std::to_integer<uint8_t>(buffer[0]) == 1);
}

using namespace std::chrono_literals;

static constexpr auto TIME_BETWEEN_HEARTBEATS = 50ms;
static constexpr auto TIMEOUT_DURATION = 1s;

struct Connection {
    Connection(Wrapper *wrapper);
    ~Connection();

    sockaddr_in address = {};
    void bind(uint16_t mtu);
    void connect(sockaddr_in peer_address, uint16_t mtu);
    void stop();
    void send(std::span<const std::byte> buffer);
    void send_heartbeat();

    enum class Status {
        Unbound,
        Listening,
        Connected,
    };

    Status status = Status::Unbound;

    std::mutex connection_state_mutex;
private:
    void thread_function();
    void cleanup();
    void prime(Receive_From_Resources &resources);
    void handle(Receive_From_Resources &resources);
    void disconnect();

    std::mutex send_mutex;
    std::thread thread;

    Wrapper *wrapper = nullptr;
    uint16_t mtu = 0;
    sockaddr_in peer_address = {};

    int socket = -1;
    int epoll = -1;
    int stop_eventfd = -1;
    int interrupt_socket_eventfd = -1;
    int heartbeat_timerfd = -1;
    int peer_heartbeat_timerfd = -1;

    enum : uint32_t {
        EPOLL_EVENTFD_STOP = 1,
        EPOLL_SOCKET_IN,
        EPOLL_EVENTFD_INTERRUPT_SOCKET,
        EPOLL_TIMERFD_HEARTBEAT,
        EPOLL_TIMERFD_PEER_HEARTBEAT,
    };
};

struct Connection_Manager {
private:
    Wrapper *wrapper = nullptr;
public:
    friend struct Connection;
    Connection_Manager(Wrapper *wrapper);
    ~Connection_Manager();
    void send(std::span<const std::byte> packet_buffer);
    void connect(std::string_view port);
    bool connected() const;
    Connection connection;
private:
    bool reset_connection_cooldown(); // Returns `false` if the previous cooldown hadn't expired.
    void thread_function();
    void receive(Receive_From_Resources &resources);
    void connect_socket();
    void cleanup();
    static constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD = 50ms;
    static constexpr std::chrono::seconds CONNECTION_COOLDOWN = 1s;
    static constexpr std::chrono::milliseconds BROADCAST_TIMER_PERIOD = 100ms;

    enum : uint32_t {
        EPOLL_EVENT_SHUTDOWN = 1,
        EPOLL_SOCKET_READABLE,
        EPOLL_TIMER_BROADCAST,
        EPOLL_TIMER_REQUEST_MISSING_PACKETS,
    };

    uint16_t port = 0;
    int socket = -1;
    int epoll = -1;
    int shutdown_eventfd = -1;
    int broadcast_timer = -1;
    int request_missing_packets_timer = -1;
    int connection_cooldown_timer = -1;

    sockaddr_in address = {};
    sockaddr_in broadcast_address = {};
    uint16_t mtu = 0;
    std::thread thread;
    std::mutex send_mutex;
};