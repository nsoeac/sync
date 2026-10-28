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

void Connection::bind(uint16_t mtu_) {
    mtu = mtu_;
    address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    address.sin_port = 0;
    if (::bind(socket, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == -1) {
        ndk::error("bind");
    }

    socklen_t address_length = sizeof(address);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&address), &address_length) == -1) {
        ndk::error("getsockname");
    }

    print_info(std::format("Bound connection socket to {}", sockaddr_in_to_string(address)));

    status = Status::Listening;

    thread = std::thread(&Connection::thread_function, this);
}

Connection::Connection(Wrapper *wrapper) :
    wrapper(wrapper) {
    if ((socket = ::socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        ndk::error("socket");
    }

    epoll.add(stop_eventfd.base(), EPOLLIN, { .u32 = EPOLL_EVENTFD_STOP });
    epoll.add(socket, EPOLLIN | EPOLLET, { .u32 = EPOLL_SOCKET_IN });
    epoll.add(interrupt_socket_eventfd.base(), EPOLLIN, { .u32 = EPOLL_EVENTFD_INTERRUPT_SOCKET });
    epoll.add(heartbeat_timerfd.base(), EPOLLIN, { .u32 = EPOLL_TIMERFD_HEARTBEAT });
    epoll.add(peer_heartbeat_timerfd.base(), EPOLLIN, { .u32 = EPOLL_TIMERFD_PEER_HEARTBEAT });
}

Connection::~Connection() {
    cleanup();
}

void Connection::stop() {
    if (!thread.joinable()) {
        return;
    }

    stop_eventfd.write(1);

    // TODO: What is this doing?

    epoll_event event = {};
    if (epoll_wait(epoll.base(), &event, 1, -1) == -1) {
        ndk::error("epoll_wait");
    }
}

void Connection::cleanup() {
    stop();
    ndk::detail::close_fd(socket);
}

void Connection::connect(sockaddr_in peer_address_, uint16_t mtu_) {
    if (!wrapper->connection_manager.reset_connection_cooldown()) {
        print_warn(std::format("Not connecting to peer {} due to connection cooldown", sockaddr_in_to_string(peer_address_)));
        return;
    }

    mtu = mtu_;
    peer_address = peer_address_;

    if (::connect(socket, reinterpret_cast<sockaddr *>(&peer_address), sizeof(peer_address)) == -1) {
        ndk::error("connect");
    }

    print_info(std::format("Connected to peer: {}", sockaddr_in_to_string(peer_address)));

    status = Status::Connected;

    heartbeat_timerfd.arm_once(TIME_BETWEEN_HEARTBEATS);
    peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);

    interrupt_socket_eventfd.write(1);
}

void Connection::prime(Receive_From_Resources &resources) {
    using enum Status;

    while (true) {
        switch (status) {
        case Connected: {
            resources.bytes_received = recv(socket, resources.buffer.data(), resources.buffer.size(), 0);
            if (resources.bytes_received >= 0) {
                peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);
                print_debug("Peer heartbeat timer reset");
                handle(resources);
            } else if (resources.bytes_received == -1) {
                if (errno == EWOULDBLOCK) {
                    return;
                } else {
                    ndk::error("recv");
                }
            } else {
                throw std::runtime_error("Invalid recv return value");
            }
            break;
        }
        case Listening: {
            resources.bytes_received = recvfrom(socket, resources.buffer.data(), resources.buffer.size(), 0, reinterpret_cast<sockaddr *>(&resources.address), &resources.address_length);
            if (resources.bytes_received >= 0) {
                handle(resources);
            } else if (resources.bytes_received == -1) {
                if (errno == EWOULDBLOCK) {
                    return;
                } else {
                    ndk::error("recvfrom");
                }
            } else {
                throw std::runtime_error("Invalid recvfrom return value");
            }
            break;
        }
        default:
            throw std::runtime_error("Invalid status for receiving");
        }
    }
}

void Connection::handle(Receive_From_Resources &resources) {
    using enum Status;

    resources.buffer.resize(resources.bytes_received);

    switch (status) {
    case Connected: {
        if (is_acknowledgement_packet(resources.buffer)) {
            print_debug("Acknowledgement packet received");
            wrapper->application.on_connected();
        } else if (!is_heartbeat(resources.buffer)) {
            print_debug(std::format("recv received {} bytes", resources.bytes_received));
            wrapper->message_manager.receive(resources.buffer);
        }
        break;
    }
    case Listening: {
        if (resources.address.sin_family != AF_INET) {
            throw std::runtime_error("Non-IPv4 broadcast received?");
        }

        if (is_broadcast(resources.buffer)) {
            Broadcast broadcast{ resources.buffer };
            if (address > resources.address) {
                sockaddr_in peer_address = resources.address;
                peer_address.sin_port = htons(broadcast.port);

                // Connect.

                uint16_t minimum_mtu = std::min(broadcast.mtu, mtu);
                connect(peer_address, minimum_mtu);

                // Send handshake broadcast.

                Handshake_Broadcast handshake{ ntohs(address.sin_port), mtu, peer_address.sin_addr.s_addr };
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&handshake), sizeof(handshake) };
                wrapper->connection_manager.send(send_buffer);

                print_debug(std::format("Handshake broadcast sent advertising port {} MTU {} for peer address {}.{}.{}.{}", handshake.port, handshake.mtu, handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3]));
            } else {
                print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", sockaddr_in_to_string(resources.address), broadcast.port));
            }
        } else if (is_handshake_broadcast(resources.buffer)) {
            Handshake_Broadcast handshake{ resources.buffer };

            in_addr_t handshake_address;
            static_assert(sizeof(handshake_address) == sizeof(handshake.address));
            std::memcpy(&handshake_address, handshake.address, sizeof(handshake_address));

            if (handshake_address == address.sin_addr.s_addr) {
                if (resources.address < address) {
                    throw std::runtime_error(std::format("Unexpected handshake packet from {} whose IP address is lower than this device's ({})", sockaddr_in_to_string(resources.address), sockaddr_in_to_string(address)));
                }

                sockaddr_in peer_address = resources.address;
                peer_address.sin_port = htons(handshake.port);
                uint16_t minimum_mtu = std::min(handshake.mtu, mtu);

                print_debug(std::format("Connecting to {} as whose address is higher", sockaddr_in_to_string(peer_address)));
                connect(peer_address, minimum_mtu);
                wrapper->application.on_connected();

                print_debug(std::format("Sending acknowledgement", sockaddr_in_to_string(resources.address)));
                Acknowledgement_Packet ack;
                std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&ack), sizeof(ack) };
                send(send_buffer);
            } else {
                throw std::runtime_error(std::format("Unhandled peer address other than the one for this device: {}.{}.{}.{} (this is {})", handshake.address[0], handshake.address[1], handshake.address[2], handshake.address[3], sockaddr_in_to_string(address)));
            }
        } else {
            print_verbose(std::format("Handling {} bytes while listening", resources.bytes_received));

            if (!is_broadcast(resources.buffer)) {
                throw std::runtime_error(std::format("Connection::receive: Received {} bytes while unconnected (expected {})", resources.buffer.size(), sizeof(Broadcast)));
            }

            Broadcast broadcast{ resources.buffer };

            sockaddr_in new_peer_address = resources.address;
            new_peer_address.sin_port = htons(broadcast.port);

            if (!wrapper->connection_manager.reset_connection_cooldown()) {
                print_warn(std::format("Not connecting to {} because the connection cooldown has not expired", sockaddr_in_to_string(new_peer_address)));
                break;
            }

            peer_address = new_peer_address;
            mtu = broadcast.mtu;

            if (::connect(socket, reinterpret_cast<sockaddr *>(&peer_address), sizeof(peer_address)) == -1) {
                ndk::error("connect");
            }

            status = Status::Connected;

            heartbeat_timerfd.arm_once(TIME_BETWEEN_HEARTBEATS);
            peer_heartbeat_timerfd.arm_once(TIMEOUT_DURATION);

            print_debug(std::format("Passively connected to peer {}", sockaddr_in_to_string(new_peer_address)));

            wrapper->message_manager.on_connected(mtu);
        }
        break;
    }
    default:
        throw std::runtime_error("Invalid status for handling");
    }

    resources.reset();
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
    if (::connect(socket, reinterpret_cast<sockaddr *>(&unspec), sizeof(unspec)) == -1) {
        ndk::error("connect");
    }

    print_verbose("\tTurning timers off");

    heartbeat_timerfd.disarm();
    peer_heartbeat_timerfd.disarm();

    print_verbose("\tUpdating status on disconnect");

    status = Status::Listening;
}

void Connection::thread_function() {
    Receive_From_Resources resources(mtu);
    print_verbose("In connection thread function");
    prime(resources);
    while (true) {
        epoll_event event = epoll.wait();
        switch (event.data.u32) {
        case EPOLL_SOCKET_IN:
            prime(resources);
            break;
        case EPOLL_EVENTFD_STOP:
            goto STOP;
        case EPOLL_TIMERFD_HEARTBEAT:
            send_heartbeat();
            break;
        case EPOLL_TIMERFD_PEER_HEARTBEAT:
            disconnect();
            prime(resources);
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

void Connection::send(std::span<const std::byte> buffer) {
    std::scoped_lock lock(send_mutex);

    while (true) {
        if (int result = ::send(socket, buffer.data(), buffer.size(), 0); result == static_cast<int>(buffer.size())) {
            break;
        } else if ((result == -1) && (errno != EWOULDBLOCK)) {
            ndk::error("send");
        } else {
            throw std::runtime_error(std::format("write sent {} bytes out of {} bytes", result, buffer.size()));
        }
    }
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

    if ((socket = ::socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        ndk::error("socket");
    }

    int broadcast_option = 1;
    if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, &broadcast_option, sizeof(broadcast_option)) == -1) {
        ndk::error("setsockopt");
    }

    print_debug("Creating synchronisation objects");

    print_debug("Setting synchronisation object state");

    epoll.add(stop_event.base(), EPOLLIN, { .u32 = EPOLL_EVENT_SHUTDOWN });
    epoll.add(socket, EPOLLIN | EPOLLET, { .u32 = EPOLL_SOCKET_READABLE });
    epoll.add(broadcast_timer.base(), EPOLLIN, { .u32 = EPOLL_TIMER_BROADCAST });
    epoll.add(request_missing_packets_timer.base(), EPOLLIN, { .u32 = EPOLL_TIMER_REQUEST_MISSING_PACKETS });
    broadcast_timer.arm_periodic(BROADCAST_TIMER_PERIOD);
    request_missing_packets_timer.arm_periodic(REQUEST_MISSING_PACKETS_PERIOD);
}

Connection_Manager::~Connection_Manager() {
    cleanup();
}

void Connection_Manager::cleanup() {
    ndk::detail::close_fd(socket);
}

void Connection_Manager::connect(std::string_view port_) {
    port = std::atoi(port_.data());

    print_debug(std::format("Connection_Manager::connect: Port set to {}", port));

    connect_socket();
    connection.bind(mtu);

    thread = std::thread(&Connection_Manager::thread_function, this);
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

            if (bind(socket, reinterpret_cast<sockaddr *>(&bind_address), sizeof(bind_address)) == -1) {
                ndk::error("bind");
            }

            print_debug("\tConnected; getting MTU");

            ifreq broadcast_socket_info = {};
            std::memcpy(broadcast_socket_info.ifr_ifrn.ifrn_name, interface->ifa_name, strlen(interface->ifa_name));
            if (ioctl(socket, SIOCGIFMTU, &broadcast_socket_info) == -1) {
                ndk::error("ioctl");
            }

            print_debug(std::format("\tMTU is {}", broadcast_socket_info.ifr_ifru.ifru_mtu));

            address = adapter_address;
            broadcast_address = adapter_broadcast_address;
            mtu = broadcast_socket_info.ifr_ifru.ifru_mtu;

            break;
        }

    NEXT_INTERFACE:;
        interface = interface->ifa_next;
    }

    freeifaddrs(interface);
}

void Connection_Manager::send(std::span<const std::byte> packet_buffer) {
    std::scoped_lock lock(send_mutex);

    while (true) {
        if (int result = sendto(socket, packet_buffer.data(), packet_buffer.size(), 0, reinterpret_cast<sockaddr *>(&broadcast_address), sizeof(broadcast_address)); result == static_cast<int>(packet_buffer.size())) {
            break;
        } else if ((result == -1) && (errno != EWOULDBLOCK)) {
            ndk::error("sendto");
        } else {
            throw std::runtime_error(std::format("write sent {} bytes out of {} bytes", result, packet_buffer.size()));
        }
    }
}

void Connection_Manager::thread_function() {
    auto prime_recvfrom = [this](Receive_From_Resources &resources) {
        while (true) {
            resources.bytes_received = ::recvfrom(socket, resources.buffer.data(), resources.buffer.size(), 0, reinterpret_cast<sockaddr *>(&resources.address), &resources.address_length);
            if (resources.bytes_received >= 0) {
                if (resources.address == address) {
                    print_info("Ignoring broadcast from self");
                    continue; // Ignore backwash from broadcasts.
                }

                print_debug(std::format("recvfrom received {} bytes", resources.bytes_received));
                receive(resources);
            } else {
                if (errno == EWOULDBLOCK) {
                    break;
                } else {
                    ndk::error("recvfrom");
                }
            }
        }
    };

    print_debug("Connection_Manager::thread_function");
    Receive_From_Resources resources(mtu);
    prime_recvfrom(resources);
    while (true) {
        epoll_event event = epoll.wait();
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            goto SHUTDOWN;
        case EPOLL_SOCKET_READABLE:
            prime_recvfrom(resources);
            break;
        case EPOLL_TIMER_BROADCAST: {
            if (connection.status == Connection::Status::Connected) {
                break;
            }

            broadcast_timer.reset();

            Broadcast broadcast{ htons(connection.address.sin_port), mtu };
            std::span<std::byte> send_buffer{ reinterpret_cast<std::byte *>(&broadcast), sizeof(Broadcast) };
            send(send_buffer);

            break;
        }
        case EPOLL_TIMER_REQUEST_MISSING_PACKETS:
            request_missing_packets_timer.reset();

            wrapper->message_manager.request_missing_packets();
            break;
        default:
            throw std::runtime_error(std::format("Unrecognised epoll data: {}", event.data.u32));
        }
    }

SHUTDOWN:;
    print_warn("Connection_Manager::thread_function: Finished");
}

void Connection_Manager::receive(Receive_From_Resources &resources) {
    resources.buffer.resize(resources.bytes_received);

    if (is_broadcast(resources.buffer) || is_handshake_broadcast(resources.buffer)) {
        print_debug("Ignoring broadcast/handshake broadcast on connection manager object (already connected)");
        return;
    }

    resources.reset();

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