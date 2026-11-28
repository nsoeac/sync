#pragma once

#include "stub.hpp"

#include <common/log.hpp>
#include <common/thread.hpp>
#include <common/networking.hpp>
#include <common/message_manager/message_manager.hpp>
#include <common/queue.hpp>
#include <common/application/event.hpp>
#include <common/wait_pool.hpp>
#include <common/application/event.hpp>

namespace detail {

#if defined(_MSC_VER)
inline constexpr char CONNECTION_MODULE_NAME[] = "Connection";
inline constexpr char CONNECTION_MANAGER_MODULE_NAME[] = "Connection Manager";
#else
inline constexpr char CONNECTION_MODULE_NAME[] = "sync.connection";
inline constexpr char CONNECTION_MANAGER_MODULE_NAME[] = "sync.connection_manager";
#endif

inline constexpr Log_Level CONNECTION_MANAGER_LOG_LEVEL = Log_Level::Debug;

inline constexpr std::chrono::milliseconds REQUEST_MISSING_PACKETS_PERIOD{ 100 };

}

struct Connection_Manager : Module_Logger<detail::CONNECTION_MANAGER_MODULE_NAME, detail::CONNECTION_MANAGER_LOG_LEVEL> {
    struct Init {
        uint16_t service_port;
        sockaddr_in local_address;
        sockaddr_in remote_address;
        Init(uint16_t service_port, sockaddr_in local_address, sockaddr_in remote_address);
    };

    Signal_Queue<Connection_Manager_Events, 64> events_in;
    Connection_Manager(const Init &init, Application_Events *events_out);
    static Init create_init(uint16_t service_port);
private:
    struct Stub_Heartbeat_Event {
        Stub *stub;
        explicit Stub_Heartbeat_Event(Stub *stub);
    };

    struct Stub_Socket_Event {
        Stub *stub;
        explicit Stub_Socket_Event(Stub *stub);
    };

    enum class Wait_Object : uint32_t {
        Socket,
        Broadcast,
        Event,
        Stop,
    };

    static constexpr std::chrono::milliseconds BROADCAST_PERIOD{ 100 };
    static constexpr bool FLIP_ADDRESS_CHECKS = false; // For debugging only.
    const uint16_t service_port;
    const sockaddr_in local_address;
    const sockaddr_in broadcast_address;
    size_t next_connection_identifier = 0;
    std::list<Stub> stubs;
    std::map<lib::wait_handle, std::variant<Wait_Object, Stub_Heartbeat_Event, Stub_Socket_Event>> wait_map;
    lib::socket socket;
    lib::repeater broadcast_repeater;
    lib::dynamic_wait_pool wait_pool;
    Application_Events *events_out;
    lib::jthread thread;
    bool can_connect_automatically = false; // From UI.
    Stub &get_idle_stub();
    void handle_stale_stub(Stub &stub);
    void handle_stub_socket_event(Stub &stub);
    void handle_stub_heartbeat_event(Stub &stub);
    void handle_stub_connection_established(Stub &stub);
    void remove_stub_wait_objects(Stub &stub);
    void send(std::span<const std::byte> buffer);
    void loop();
    void connect_stub(Stub &stub, const sockaddr_in &socket_address);
    void handle(const sockaddr_in &address, std::span<const std::byte> payload);
    void handle_ui_events();
    void handle_broadcast(const sockaddr_in &source_socket_address, const std::span<const std::byte> &payload);
    void handle_handshake(const sockaddr_in &source_socket_address, const std::span<const std::byte> &payload);
    void do_broadcast();
    void prime();
    void print_wait_map();
    static lib::threads::return_type thread_entry_point(lib::threads::argument_type);
};

struct Connection : Module_Logger<detail::CONNECTION_MODULE_NAME, detail::CONNECTION_MANAGER_LOG_LEVEL> {
    Connection(Connection_Ready &&connection_ready, Application_Events *events);
    void send(std::span<const std::byte> buffer);
    sockaddr_in local_address() const;
    sockaddr_in remote_address() const;
    bool timed_out() const;
    [[nodiscard]] lib::mm::Outbound_Handle &create_outbound_handle();
    Connection_ID id() const;
private:
    enum class Wait_Object : uint32_t {
        Socket,
        Heartbeat,
        Peer_Timeout,
        Missing_Packets,
        Stop,
        Message_Manager,
    };

    Connection_Manager &manager;
    Connection_ID id_;
    Application_Events *events_out;
    bool timed_out_ = false;
    lib::repeater heartbeat_repeater;
    lib::timer peer_heartbeat_timer;
    lib::repeater request_missing_packets_repeater;
    lib::mm::Message_Manager message_manager;
    lib::wait_pool<6> wait_pool;
    std::optional<sockaddr_in> peer_address;
    lib::socket socket;
    lib::jthread thread;
    static lib::threads::return_type thread_entry(lib::threads::argument_type);
    void handle_completed_message(std::vector<std::byte> &&buffer);
    void send_connection_data(std::span<const std::byte> buffer);
    void prime();
    void handle(std::span<std::byte> buffer);
    void loop();
};