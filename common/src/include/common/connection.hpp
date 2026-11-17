#pragma once

#include <common/log/log.hpp>
#include <common/thread.hpp>
#include <common/socket.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/queue.hpp>

struct Adapter_Info {
    sockaddr_in unicast;
    sockaddr_in broadcast;
    Adapter_Info(sockaddr_in unicast, sockaddr_in broadcast);
};

struct Broadcast {
    uint16_t port = 0; // In host byte-order.
    Broadcast(std::span<const std::byte> buffer);
    Broadcast(uint16_t port);
};

struct Handshake_Broadcast {
    uint16_t port;
    uint8_t octets[4];
    Handshake_Broadcast(std::span<const std::byte> buffer);
    Handshake_Broadcast(const sockaddr_in &socket_local_address);
    sockaddr_in address() const;
};

struct Acknowledgement_Packet {
    uint8_t acknowledgement = 1;
};

static_assert(sizeof(Broadcast) != sizeof(Handshake_Broadcast));
static_assert(sizeof(Handshake_Broadcast) != sizeof(Acknowledgement_Packet));

template <>
struct std::formatter<sockaddr_in> {
    constexpr auto parse(auto &context) {
        return context.begin();
    }

    auto format(const sockaddr_in &address, auto &context) const {
        static_assert(sizeof(address.sin_addr) == 4);
        std::span<const uint8_t> octets{ reinterpret_cast<const uint8_t *>(&address.sin_addr), sizeof(address.sin_addr) };
        return std::format_to(context.out(), "{}.{}.{}.{}:{}", octets[0], octets[1], octets[2], octets[3], ntohs(address.sin_port));
    }
};

[[nodiscard]] Adapter_Info get_adapter_info();
[[nodiscard]] bool is_broadcast(std::span<const std::byte> buffer);
[[nodiscard]] bool is_handshake_broadcast(std::span<const std::byte> buffer);
[[nodiscard]] bool is_acknowledgement_packet(std::span<const std::byte> buffer);
[[nodiscard]] bool is_heartbeat(std::span<const std::byte> buffer);
[[nodiscard]] std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right);
[[nodiscard]] bool operator==(const sockaddr_in &left, const sockaddr_in &right);

struct Connection_Settings_Changed {
    bool can_connect_automatically;

    Connection_Settings_Changed(bool can_connect_automatically) : can_connect_automatically{ can_connect_automatically } {}
};

using Connection_UI_Event = std::variant<Connection_Settings_Changed>; // TODO: Rename this.

struct Message_Received {
    std::vector<std::byte> buffer;
    Message_Received(std::vector<std::byte> &&buffer);
};

struct Connected {
    sockaddr_in address;
    Connected(sockaddr_in address);
};

struct Disconnected {};

using Connection_Event = std::variant<Message_Received, Connected, Disconnected>;

using namespace std::chrono_literals;

namespace detail {

#if !defined(_MSC_VER)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-designated-field-initializers"
#endif

inline constexpr addrinfo HINTS = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM, .ai_protocol = IPPROTO_UDP };

#if !defined(_MSC_VER)
#pragma clang diagnostic pop
#endif

#if defined(_MSC_VER)
inline constexpr char CONNECTION_MODULE_NAME[] = "Connection";
inline constexpr char CONNECTION_MANAGER_MODULE_NAME[] = "Connection Manager";
#else
inline constexpr char CONNECTION_MODULE_NAME[] = "conn";
inline constexpr char CONNECTION_MANAGER_MODULE_NAME[] = "conn_mgr";
#endif

constexpr Log_Level LOG_LEVEL = Log_Level::Debug;

};

static constexpr auto HEARTBEAT_PERIOD = 100ms;
static constexpr auto TIMEOUT_DURATION = 1s;

struct Connection : Module_Logger<detail::CONNECTION_MODULE_NAME, detail::LOG_LEVEL> {
    Connection(struct Wrapper_Base *wrapper, const sockaddr_in &local_address);
    ~Connection();
    void connect(sockaddr_in peer_address);
    void disconnect();
    static lib::threads::return_type thread_entry(lib::threads::argument_type);

    void send_application_data(std::span<const std::byte> buffer);
    void send(std::span<const std::byte> buffer);
    void handle_completed_message(std::vector<std::byte> &&buffer);
private:
    friend struct Connection_Manager;
    struct Wrapper_Base *wrapper;
    struct Connection_Wrapper *connection_wrapper;

    enum class Wait_Object : uint32_t {
        Receive_Event,
        Interrupt_Socket_Event,
        Heartbeat_Repeater,
        Peer_Heartbeat_Timer, // When this timer is signaled, the connection has timed out as the peer has stopped responding.
        Request_Missing_Packets_Repeater,
        Stop_Event,
    };

    struct Synchronisation {
        Synchronisation(Connection *connection);
        Wait_Object wait();
    private:
#if defined(_MSC_VER)
        std::array<HANDLE, 6> wait_objects;
#else
        ndk::epoll epoll{ 0 };
#endif
    };

    lib::event stop_event;
    lib::event receive_event;
    lib::event interrupt_socket_event;
    lib::repeater heartbeat_repeater;
    lib::timer peer_heartbeat_timer;
    lib::repeater request_missing_packets_repeater;
    std::mutex send_mutex;
    lib::socket socket{ detail::HINTS };
    lib::thread thread;
    lib::mm::Message_Manager message_manager;
    Synchronisation sync;

    void prime();
    void handle(std::span<std::byte> buffer);
    void loop();
    void on_connected();
    void send_heartbeat();
};

struct Connection_Manager : Module_Logger<detail::CONNECTION_MANAGER_MODULE_NAME, detail::LOG_LEVEL> {
    struct Init_State {
        struct Wrapper_Base *wrapper;
        uint16_t service_port;
        sockaddr_in local_address;
        sockaddr_in remote_address;
        Init_State(struct Wrapper_Base *wrapper, uint16_t service_port, sockaddr_in local_address, sockaddr_in remote_address);
    };

    Connection_Manager(const Init_State &init_state);
private:
    struct Wrapper_Base *wrapper;
public:
    lib::thread thread;
    Signal_Queue<Connection_UI_Event, 64> events;
    void send(std::span<const std::byte> buffer);
    void send_application_data(std::span<const std::byte> buffer);
private:
    friend struct Connection;

    enum class Wait_Object : uint32_t {
        Receive_Event,
        Broadcast_Timer,
        Connection_Cooldown, // Use for disconnecting a connection that hasn't been confirmed.
        Event,
        Client_Intends_To_Disconnect,
        Stop_Event, // Not owned by this object.
    };

    struct Synchronisation {
        Synchronisation(Connection_Manager *connection_manager);
        Wait_Object wait();
    private:
#if defined(_MSC_VER)
        std::array<HANDLE, 6> wait_objects;
#else
        ndk::epoll epoll{ 0 };
#endif
    };

    // Config.

    uint16_t service_port;
    sockaddr_in local_address; // We need this because we bind to 0.0.0.0.
    sockaddr_in broadcast_address;

    // From UI.

    bool can_connect_automatically = false;

    // Initialised immediately.

    lib::event client_intends_to_disconnect_event;
    lib::socket socket{ detail::HINTS };
    lib::repeater broadcast_repeater;
    lib::timer connection_cooldown_timer;
    std::mutex send_mutex;
    Synchronisation sync;
    Connection connection;

    bool awaiting_connection_confirmation = false;

    void on_disconnected();
    void on_connected();
    void loop();
    void handle(const sockaddr_in &address, std::span<const std::byte> buffer);
    void do_broadcast();
    void prime();
    static lib::threads::return_type thread_entry_point(lib::threads::argument_type);
};

Connection_Manager::Init_State create_connection_manager_init_state(struct Wrapper_Base *wrapper, uint16_t service_port);