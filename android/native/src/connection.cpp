#include "application.hpp"

#include "utility.hpp"

std::strong_ordering operator<=>(const sockaddr_in &left, const sockaddr_in &right) {
    uint32_t left_value = bswap_32(left.sin_addr.s_addr);
    uint32_t right_value = bswap_32(right.sin_addr.s_addr);
    return left_value <=> right_value;
}

bool operator==(const sockaddr_in &left, const sockaddr_in &right) {
    return left.sin_addr.s_addr == right.sin_addr.s_addr;
}

std::string sockaddr_in_to_string(const sockaddr_in &address) {
    std::string string(INET_ADDRSTRLEN + 6, '\0');
    if (inet_ntop(AF_INET, &address.sin_addr, string.data(), static_cast<socklen_t>(string.size())) == nullptr) {
        ndk::error("inet_ntop");
    }

    auto it = std::ranges::find(string, '\0');
    it = std::format_to(it, ":{}", ntohs(address.sin_port));
    string.resize(it - string.begin());

    return string;
}

void Connection::bind() {
    address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    address.sin_port = 0;
    socket.bind(address);
    print_info(std::format("Bound connection socket to {}", socket.local_address()));

    status = Status::Listening;

    thread = lib::thread{ Connection::thread_entry, this, "Sync Conn" };
}

Connection::Connection(Wrapper *wrapper) :
    wrapper(wrapper) {
    epoll.add(stop_eventfd.base(), EPOLLIN, { .u32 = EPOLL_EVENTFD_STOP });
    epoll.add(socket.base(), EPOLLIN | EPOLLET, { .u32 = EPOLL_SOCKET_IN });
    epoll.add(interrupt_socket_eventfd.base(), EPOLLIN, { .u32 = EPOLL_EVENTFD_INTERRUPT_SOCKET });
    epoll.add(heartbeat_timerfd.base(), EPOLLIN, { .u32 = EPOLL_TIMERFD_HEARTBEAT });
    epoll.add(peer_heartbeat_timerfd.base(), EPOLLIN, { .u32 = EPOLL_TIMERFD_PEER_HEARTBEAT });
    epoll.add(request_missing_packets_timer.base(), EPOLLIN, { .u32 = EPOLL_TIMERFD_REQUEST_MISSING_PACKETS });
}

void Connection::stop() {
    thread.join();
    stop_eventfd.write(1);

    // TODO: What is this doing?

    epoll_event event = {};
    if (epoll_wait(epoll.base(), &event, 1, -1) == -1) {
        ndk::error("epoll_wait");
    }
}

void Connection::connect(sockaddr_in peer_address_) {
    if (!wrapper->connection_manager.reset_connection_cooldown()) {
        print_warn(std::format("Not connecting to peer {} due to connection cooldown", sockaddr_in_to_string(peer_address_)));
        return;
    }

    peer_address = peer_address_;

    socket.connect(peer_address);
    print_info(std::format("Connected to peer: {}", sockaddr_in_to_string(peer_address)));

    status = Status::Connected;

    heartbeat_timerfd.arm_once(TIME_BETWEEN_HEARTBEATS);
    peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);

    interrupt_socket_eventfd.write(1);
}

void Connection::prime() {
    using enum Status;

    while (true) {
        switch (status) {
        case Connected: {
            if (auto opt = socket.receive(resource)) {
                peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);
                print_debug("Peer heartbeat timer reset");
                handle(*opt);
            }
            break;
        }
        case Listening: {
            if (auto opt = socket.receive_from(resource)) {
                handle(*opt);
            }
            break;
        }
        default:
            throw std::runtime_error("Invalid status for receiving");
        }
    }
}

void Connection::on_connected() {
    status = Status::Connected;

    print_debug(std::format("Connected to {}", peer_address));
    heartbeat_timerfd.arm_periodic(TIME_BETWEEN_HEARTBEATS);
    request_missing_packets_timer.arm_periodic(TIME_BETWEEN_HEARTBEATS);
    interrupt_socket_eventfd.write(1);

    wrapper->message_manager.on_connected(ndk::Receive_Resource::PACKET_SIZE);
}

void Connection::handle(std::span<std::byte> buffer) {
    using enum Status;

    switch (status) {
    case Connected: {
        if (is_acknowledgement_packet(buffer)) {
            print_debug("Acknowledgement packet received");
            wrapper->application.on_connected();
        } else {
            peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);
            if (!is_heartbeat(buffer)) {
                wrapper->message_manager.receive(buffer);
            }
        }
        break;
    }
    case Listening: {
        if (is_broadcast(buffer)) {
            Broadcast broadcast{ buffer };
            if (wrapper->connection_manager.address > resource.address) {
                sockaddr_in peer_address = resource.address;
                peer_address.sin_port = htons(broadcast.port);

                // Connect.

                connect(peer_address);

                // Send handshake broadcast.

                Handshake_Broadcast handshake{ ntohs(socket.local_address().sin_port), ndk::Receive_Resource::PACKET_SIZE, peer_address.sin_addr.s_addr };
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&handshake), sizeof(handshake) };
                wrapper->connection_manager.socket.send(send_buffer);

                print_debug(std::format("Handshake broadcast sent advertising port {} MTU {} for peer address {}.{}.{}.{}", handshake.port, handshake.mtu, handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3]));
            } else {
                print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", resource.address, broadcast.port));
            }
        } else if (is_handshake_broadcast(buffer)) {
            Handshake_Broadcast handshake{ buffer };

            uint32_t handshake_address;
            static_assert(sizeof(handshake_address) == sizeof(handshake.address));
            std::memcpy(&handshake_address, handshake.address, sizeof(handshake_address));

            if (handshake_address == wrapper->connection_manager.address.sin_addr.s_addr) {
                if (resource.address < wrapper->connection_manager.address) {
                    throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", resource.address, wrapper->connection_manager.address));
                }

                sockaddr_in peer_address = resource.address;
                peer_address.sin_port = htons(handshake.port);

                print_debug(std::format("Connecting to {} as whose address is higher", peer_address));
                connect(peer_address);
                wrapper->application.on_connected();

                print_debug(std::format("Sending acknowledgement to {}", resource.address));
                Acknowledgement_Packet ack;
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&ack), sizeof(ack) };
                send(send_buffer);
            } else {
                throw std::runtime_error(std::format("Unhandled peer address other than the one for this device: {}.{}.{}.{} (this is {})", handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3], wrapper->connection_manager.address));
            }
        } else {

            if (!wrapper->connection_manager.reset_connection_cooldown()) {
                print_debug(std::format("Not connecting to {} because of connection cooldown", resource.address));
                return;
            }

            if (buffer.size() != sizeof(Broadcast)) {
                throw std::runtime_error(std::format("Expected {} bytes while unconnected but got {}", sizeof(Broadcast), buffer.size()));
            }

            Broadcast broadcast{ buffer };
            peer_address = resource.address; // The packet will be from 'socket 2' so it will already have the port.

            socket.connect(peer_address);

            on_connected();
        }
        break;
    }
    default:
        throw std::runtime_error("Invalid status for handling");
    }
}

void Connection::disconnect() {
    print_verbose("Calling application disconnect handler");

    wrapper->application.on_disconnected();

    print_verbose("Application disconnect handler completed");

    if (status == Status::Listening) {
        print_warn("Not disconnecting while listening");
        return;
    } else if (status == Status::Unbound) {
        throw std::runtime_error("Invalid status for disconnecting");
    }

    print_verbose("Disconnecting");

    sockaddr_in unspec = {};
    socket.connect(unspec);

    print_verbose("\tTurning timers off");

    heartbeat_timerfd.disarm();
    peer_heartbeat_timerfd.disarm();

    print_verbose("\tUpdating status on disconnect");

    status = Status::Listening;
}

void Connection::loop() {
    print_verbose("In connection thread function");
    prime();
    while (true) {
        epoll_event event = epoll.wait();
        switch (event.data.u32) {
        case EPOLL_SOCKET_IN:
            prime();
            break;
        case EPOLL_EVENTFD_STOP:
            goto STOP;
        case EPOLL_TIMERFD_HEARTBEAT:
            send_heartbeat();
            break;
        case EPOLL_TIMERFD_PEER_HEARTBEAT:
            disconnect();
            prime();
            break;
        case EPOLL_EVENTFD_INTERRUPT_SOCKET:
            std::ignore = interrupt_socket_eventfd.read();
            break;
        default:
            throw std::runtime_error(std::format("Unexpected event data {}", event.data.u32));
        }
    }

STOP:;
}

void *Connection::thread_entry(void *argument) {
    Connection &connection = *reinterpret_cast<Connection *>(argument);
    connection.loop();
    return nullptr;
}

void Connection::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock(send_mutex);
    socket.send(buffer);
}

void Connection::send_heartbeat() {
    std::vector<std::byte> packet(sizeof(uint64_t));
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
    heartbeat_timerfd.arm_once(TIME_BETWEEN_HEARTBEATS);
}

Connection_Manager::Connection_Manager(Wrapper *wrapper) :
    wrapper(wrapper),
    connection(wrapper) {
    print_debug("Creating socket");
    socket.set_broadcast();
    print_debug("Setting synchronisation object state");
    epoll.add(stop_event.base(), EPOLLIN, { .u32 = EPOLL_EVENT_SHUTDOWN });
    epoll.add(socket.base(), EPOLLIN | EPOLLET, { .u32 = EPOLL_SOCKET_READABLE });
    epoll.add(broadcast_timer.base(), EPOLLIN, { .u32 = EPOLL_TIMER_BROADCAST });
    broadcast_timer.arm_periodic(BROADCAST_TIMER_PERIOD);
}

void Connection_Manager::connect(std::string_view port_) {
    port = std::atoi(port_.data());

    print_debug(std::format("Connection_Manager::connect: Port set to {}", port));

    connect_socket();
    connection.bind();

    thread = lib::thread{ Connection_Manager::thread_entry, this, "Sync Conn Mgr" };
}

void Connection_Manager::connect_socket() {
    print_debug("Finding broadcast address");

    ifaddrs *interface = nullptr;
    if (getifaddrs(&interface) == -1) {
        ndk::error("getifaddrs");
    }

    unsigned int required_flags = IFF_UP | IFF_RUNNING | IFF_BROADCAST;
    unsigned int invalid_flags = IFF_LOOPBACK | IFF_NOARP;

    while (interface != nullptr) {
        bool is_ipv4 = interface->ifa_addr->sa_family == AF_INET;
        bool has_valid_flags = ((interface->ifa_flags & required_flags) == required_flags) && !(interface->ifa_flags & invalid_flags);

        if (!is_ipv4) {
            print_debug(std::format("Interface {} is not IPv4", interface->ifa_name));
            goto NEXT_INTERFACE;
        } else if (!has_valid_flags) {
            print_debug(std::format("Interface {} lacks required flags or has invalid flags", interface->ifa_name));
            goto NEXT_INTERFACE;
        } else {
            print_debug(std::format("Interface: {}", interface->ifa_name));
        }

        {
            sockaddr_in adapter_address = {};
            std::memcpy(&adapter_address, interface->ifa_addr, sizeof(sockaddr_in));

            char *address_string = inet_ntoa(adapter_address.sin_addr);
            print_debug(std::format("\tAddress: {}", address_string));

            std::string interface_flags = stringify_siocgifflags(interface->ifa_flags);
            print_debug(std::format("\tFlags: {}", interface_flags));

            sockaddr_in mask_address = {};
            std::memcpy(&mask_address, interface->ifa_netmask, sizeof(sockaddr_in));
            sockaddr_in adapter_broadcast_address = adapter_address;
            adapter_broadcast_address.sin_port = htons(port);
            uint32_t mask = 0;
            std::memcpy(&mask, &mask_address.sin_addr, sizeof(mask));
            adapter_broadcast_address.sin_addr.s_addr |= ~mask;

            sockaddr_in bind_address = {};
            bind_address.sin_family = AF_INET;
            bind_address.sin_addr.s_addr = INADDR_ANY;
            bind_address.sin_port = htons(port);

            std::vector<char> sockname_string(INET_ADDRSTRLEN);
            if (inet_ntop(adapter_broadcast_address.sin_family, &adapter_broadcast_address.sin_addr, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == nullptr) {
                ndk::error("inet_ntop");
            }

            print_debug(std::format("\tBinding to all local interfaces to use broadcast address {}", sockname_string.data()));

            socket.bind(bind_address);

            print_debug("\tConnected");

            address = adapter_address;
            broadcast_address = adapter_broadcast_address;
            break;
        }

    NEXT_INTERFACE:;
        interface = interface->ifa_next;
    }

    freeifaddrs(interface);
}

void Connection_Manager::send(std::span<const std::byte> packet_buffer) {
    std::scoped_lock lock(send_mutex);
    socket.send_to(packet_buffer, broadcast_address);
}

void Connection_Manager::loop() {
    auto prime_recvfrom = [this](ndk::Receive_Resource &resource) {
        while (true) {
            if (auto opt = socket.receive_from(resource)) {
                print_debug(std::format("recvfrom received {} bytes", (*opt).size()));
                receive(*opt);
            }
        }
    };

    print_debug("Connection_Manager::thread_function");
    prime_recvfrom(resource);
    while (true) {
        epoll_event event = epoll.wait();
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            goto SHUTDOWN;
        case EPOLL_SOCKET_READABLE:
            prime_recvfrom(resource);
            break;
        case EPOLL_TIMER_BROADCAST: {
            if (connection.status == Connection::Status::Connected) {
                break;
            }

            broadcast_timer.reset();

            Broadcast broadcast{ htons(connection.address.sin_port), ndk::Receive_Resource::PACKET_SIZE };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&broadcast), sizeof(Broadcast) };
            send(send_buffer);

            break;
        }
        default:
            throw std::runtime_error(std::format("Unrecognised epoll data: {}", event.data.u32));
        }
    }

SHUTDOWN:;
    print_warn("Connection_Manager::thread_function: Finished");
}

void *Connection_Manager::thread_entry(void *argument) {
    Connection_Manager &connection_manager = *reinterpret_cast<Connection_Manager *>(argument);
    connection_manager.loop();
    return nullptr;
}

void Connection_Manager::receive(std::span<std::byte> buffer) {
    if (is_broadcast(buffer) || is_handshake_broadcast(buffer)) {
        print_debug("Ignoring broadcast/handshake broadcast on connection manager object (already connected)");
        return;
    }

    throw std::runtime_error("Deprecated?"); // TODO
}

bool Connection_Manager::reset_connection_cooldown() {
    if (connection_cooldown_timer.armed()) {
        return false;
    }

    connection_cooldown_timer.arm_once(CONNECTION_COOLDOWN);

    return true;
}

bool Connection_Manager::connected() const {
    return connection.status == Connection::Status::Connected;
}