#pragma once

#include "application/event.hpp"
#include "semaphore_queue.hpp"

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
    DWORD byte_count = 0;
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

WSABUF get_wsabuf(std::span<const std::byte> span);
[[nodiscard]] std::vector<Adapter_Info> get_adapter_infos();
std::string in_string(sockaddr_in &address);

static constexpr auto TIME_BETWEEN_HEARTBEATS = 50ms;
static constexpr auto TIMEOUT_DURATION = 1s;

static constexpr LARGE_INTEGER RELATIVE_DUE_NOW = { .QuadPart = -1 };
static constexpr LARGE_INTEGER TIMEOUT_RELATIVE_DUE = { .QuadPart = -to_100ns_intervals(TIMEOUT_DURATION) };
static constexpr LARGE_INTEGER REQUEST_MISSING_PACKETS_RELATIVE_DUE = { .QuadPart = -to_100ns_intervals(TIME_BETWEEN_HEARTBEATS) };

static constexpr LONG BROADCAST_TIMER_PERIOD = to_ms(100ms);
static constexpr LONG HEARTBEAT_PERIOD = to_ms(100ms);

struct Connection_Thread_Resources {
    std::mutex mutex;
    std::condition_variable cv;
    bool resources_used = false;
    struct Connection *connection = nullptr;
    uint16_t mtu = 0;
    w32::handle stop_event;
};

struct Connection {
    Connection(Wrapper *wrapper);
    ~Connection();
    void cleanup();
    void connect(sockaddr_in peer_address, uint16_t mtu);
    void disconnect();

    enum class Status {
        Unbound,
        Listening,
        Connected,
    };

    void send(std::span<const std::byte> payload);

    // Accessors (non-const because of the mutex).

    Status status();
    uint16_t local_port();
    static DWORD thread_entry(LPVOID thread_parameter);
    std::mutex mutex;
private:
    enum Wait_Object {
        Receive_Event,
        Stop_Event, // Not owned by this object.
        Interrupt_Socket_Event,
        Heartbeat_Timer,
        Peer_Heartbeat_Timer, // When this timer is signalled, the connection has timed out as the peer has stopped responding.
        Request_Missing_Packets_Timer,
    };

    Wrapper *wrapper = nullptr;
    std::array<w32::handle, 6> wait_objects;

    std::condition_variable cv;
    SOCKET socket = INVALID_SOCKET;
    sockaddr_in local_address = {};
    sockaddr_in remote_address = {};
    Status status_ = Status::Unbound;
    uint16_t mtu = 0;

    void bind();
    void prime(Receive_From_Resources &resources);
    void handle(Receive_From_Resources &resources);
    void loop();
    void on_connected();
    void send_heartbeat();
};

struct Connection_Manager_Thread_Resources {
    std::mutex mutex;
    std::condition_variable cv;
    bool resources_used = false;
    struct Connection_Manager *connection_manager = nullptr;
    std::string_view port;
    w32::handle stop_event;
};

struct Connection_Manager {
    friend struct Connection;
    Connection_Manager(Wrapper *wrapper);
    ~Connection_Manager();
    Connection connection;
    static DWORD thread_entry(LPVOID thread_parameter);
    void start(std::string_view port, w32::handle stop_event);
    w32::thread thread;
    Semaphore_Queue<Connection_Event, 64> events;
private:
    enum Wait_Object {
        Receive_Event,
        Stop_Event, // Not owned by this object.
        Broadcast_Timer,
        Event,
    };

    Wrapper *wrapper = nullptr;
    std::array<w32::handle, 4> wait_objects;
    w32::handle connection_cooldown_timer;

    w32::thread connection_thread;
    SOCKET socket = INVALID_SOCKET;
    Adapter_Info adapter_info;
    uint16_t port = UINT16_MAX;
    static constexpr uint16_t PACKET_SIZE = 1'384; // TODO: Replace all instances of MTU with this.
    bool can_connect_automatically = false;

    void connect();
    bool reset_connection_cooldown(); // Returns `true` if a previous cooldown wasn't active.
    void loop();
    void handle_receive(Receive_From_Resources &resources);
    void cleanup();
    void send(std::span<const std::byte> packet_buffer);
};