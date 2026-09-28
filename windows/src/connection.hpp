#pragma once

static constexpr bool PRINT_CONNECTION_DEBUG_STRINGS = true;
static constexpr ADDRINFOW HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };
static constexpr sockaddr EMPTY_ADDRESS = {};

template <typename T, typename U>
constexpr LONGLONG to_100ns_intervals(std::chrono::duration<T, U> duration) {
    LONGLONG count = static_cast<LONGLONG>(std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count() / 100);
    return count;
}

template <typename T, typename U>
constexpr LONG to_ms(std::chrono::duration<T, U> duration) {
    LONG count = static_cast<LONG>(std::chrono::duration_cast<std::chrono::milliseconds>(duration).count());
    return count;
}

struct Receive_Resources {
    WSABUF wsabuf = {};
    OVERLAPPED overlapped = {};
    DWORD flags = 0;
    DWORD bytes_received = 0;
    std::vector<std::byte> buffer;
    Receive_Resources(size_t size, HANDLE event);
};

struct Receive_From_Resources {
    WSABUF wsabuf = {};
    OVERLAPPED overlapped = {};
    DWORD flags = 0;
    DWORD bytes_received = 0;
    std::vector<std::byte> buffer;
    sockaddr_in from = {};
    INT from_len = sizeof(from);
    Receive_From_Resources(size_t buffer_size, HANDLE receive_event);
    void reset();
private:
    HANDLE receive_event = NULL;
    size_t size = SIZE_MAX;
};

struct Send_Resources {
    std::span<const std::byte> buffer;
    WSABUF wsabuf = {};
    DWORD bytes_sent = 0;

    Send_Resources() = default;
    Send_Resources(std::span<const std::byte> payload);
};

struct Adapter_Info {
    sockaddr_in unicast_address;
    sockaddr_in broadcast_address;
    ULONG mtu;
};

struct Broadcast {
    uint16_t port = 0;
    uint16_t mtu = 0;
};

WSABUF get_wsabuf(std::span<const std::byte> span);
[[nodiscard]] std::vector<Adapter_Info> get_adapter_infos();
std::string sockaddr_in_to_string(sockaddr_in &address);

static constexpr LARGE_INTEGER RELATIVE_DUE_NOW = { .QuadPart = -1 };
static constexpr LARGE_INTEGER TIMEOUT_RELATIVE_DUE = { .QuadPart = -to_100ns_intervals(1s) };
static constexpr LARGE_INTEGER REQUEST_MISSING_PACKETS_RELATIVE_DUE = { .QuadPart = -to_100ns_intervals(50ms) };
static constexpr LARGE_INTEGER CONNECTION_COOLDOWN_RELATIVE_DUE = { .QuadPart = -to_100ns_intervals(1s) };

static constexpr LONG BROADCAST_TIMER_PERIOD = to_ms(100ms);
static constexpr LONG HEARTBEAT_PERIOD = to_ms(100ms);

struct Connection {
    Connection(struct Message_Manager *message_manager, struct Connection_Manager *connection_manager);
    ~Connection();
    void cleanup();
    void bind(uint16_t mtu);
    void connect(sockaddr_in peer_address, uint16_t mtu);
    void disconnect();
    void stop();

    enum class Status {
        Unbound,
        Listening,
        Connected,
    };

    void send(std::span<const std::byte> payload);

    // Accessors (non-const because of the mutex).

    Status status();
    uint16_t local_port();
private:
    enum Wait_Object {
        Receive_Event,
        Stop_Event,
        Interrupt_Socket_Event,
        Heartbeat_Timer,
        Peer_Heartbeat_Timer, // When this timer is signalled, the connection has timed out as the peer has stopped responding.
        Request_Missing_Packets_Timer,
    };

    struct Message_Manager *message_manager = nullptr;
    struct Connection_Manager *connection_manager = nullptr;
    std::array<HANDLE, 6> wait_objects;

    std::mutex mutex;
    std::condition_variable cv;
    SOCKET socket = INVALID_SOCKET;
    sockaddr_in local_address = {};
    sockaddr_in remote_address = {};
    Status status_ = Status::Unbound;
    uint16_t mtu = 0;
    std::thread thread;

    void thread_function();
    void on_connected();
    void prime_recv(Receive_From_Resources &resources);
    void prime_recvfrom(Receive_From_Resources &resources);
    void send_heartbeat();
    void handle_receive_from(Receive_From_Resources &resources);
    void handle_receive(Receive_From_Resources &resources);
};

struct Connection_Manager {
    friend struct Connection;
    Connection_Manager(struct Message_Manager *message_manager);
    ~Connection_Manager();
    void connect(std::string_view port, HANDLE stop_event);
    Connection connection;
private:
    struct Message_Manager *message_manager = nullptr;
    HANDLE stop_event = NULL; // Not owned.
    HANDLE connection_cooldown_timer = NULL; // When a connection happens, no other connection should happen until this timer has signalled.
    HANDLE broadcast_timer = NULL;
    HANDLE received_event = NULL;
    SOCKET socket = INVALID_SOCKET;
    Adapter_Info adapter_info;
    uint16_t port = UINT16_MAX;
    std::thread thread;

    bool reset_connection_cooldown(); // Returns `true` if a previous cooldown wasn't active.
    void thread_function();
    void handle_receive(Receive_From_Resources &resources);
    void cleanup();
    void send(std::span<const std::byte> packet_buffer);
};