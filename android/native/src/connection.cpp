#include "application.hpp"

#include "message_manager/message_manager.hpp"

#include "utility.hpp"

void close_fd(int &fd) {
    if (fd != -1) {
        if (close(fd) == -1) {
            throw_linux("close");
        }

        fd = -1;
    }
}

void epoll_ctl_add(int &epoll, int &fd, epoll_event &event) {
    if (epoll_ctl(epoll, EPOLL_CTL_ADD, fd, &event) == -1) {
        throw_linux("epoll_ctl");
    }
}

void reset_timer(int timerfd) {
    uint64_t timer_result = 0;
    if (read(timerfd, &timer_result, sizeof(timer_result)) == -1) {
        if (errno != EAGAIN) {
            throw_linux("read");
        }
    }
}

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
        throw_linux("inet_ntop");
    }

    auto it = std::ranges::find(string, '\0');
    it = std::format_to(it, ":{}", ntohs(address.sin_port));
    string.resize(it - string.begin());

    return string;
}

template <typename T, typename U>
void set_timerfd(int timerfd, std::chrono::duration<T, U> period) {
    itimerspec timer_spec = {};
    timer_spec.it_value = get_timespec(period);
    timer_spec.it_interval = get_timespec(period);
    if (timerfd_settime(timerfd, 0, &timer_spec, nullptr) == -1) {
        throw_linux("timerfd_settime");
    }
}

void cancel_timerfd(int timerfd) {
    itimerspec timer_spec = {};
    if (timerfd_settime(timerfd, 0, &timer_spec, nullptr) == -1) {
        throw_linux("timerfd_settime");
    }

    reset_timer(timerfd);
}

void Connection::bind(uint16_t mtu_) {
    mtu = mtu_;
    address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;

    address.sin_port = 0;
    if (::bind(socket, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == -1) {
        throw_linux("bind");
    }

    socklen_t address_length = sizeof(address);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&address), &address_length) == -1) {
        throw_linux("getsockname");
    }

    print_info(std::format("Bound connection socket to {}", sockaddr_in_to_string(address)));

    status = Status::Listening;

    thread = std::thread(&Connection::thread_function, this);
}

Connection::Connection(Application *application) :
    message_manager(&application->message_manager),
    connection_manager(&application->connection_manager),
    application(application) {
    if ((socket = ::socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        throw_linux("socket");
    }

    if ((stop_eventfd = eventfd(0, 0)) == -1) {
        throw_linux("eventfd");
    }
    if ((interrupt_socket_eventfd = eventfd(0, 0)) == -1) {
        throw_linux("eventfd");
    }

    if ((epoll = epoll_create1(0)) == -1) {
        throw_linux("epoll_create");
    }

    if ((heartbeat_timerfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }
    if ((peer_heartbeat_timerfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }

    epoll_event stop = {};
    stop.events = EPOLLIN;
    stop.data.u32 = EPOLL_EVENTFD_STOP;
    epoll_ctl_add(epoll, stop_eventfd, stop);
    epoll_event socket_receive = {};
    socket_receive.events = EPOLLIN | EPOLLET;
    socket_receive.data.u32 = EPOLL_SOCKET_IN;
    epoll_ctl_add(epoll, socket, socket_receive);
    epoll_event interrupt_socket = {};
    interrupt_socket.events = EPOLLIN;
    interrupt_socket.data.u32 = EPOLL_EVENTFD_INTERRUPT_SOCKET;
    epoll_ctl_add(epoll, interrupt_socket_eventfd, interrupt_socket);
    epoll_event heartbeat_timer = {};
    heartbeat_timer.events = EPOLLIN;
    heartbeat_timer.data.u32 = EPOLL_TIMERFD_HEARTBEAT;
    epoll_ctl_add(epoll, heartbeat_timerfd, heartbeat_timer);
    epoll_event peer_heartbeat_timer = {};
    peer_heartbeat_timer.events = EPOLLIN;
    peer_heartbeat_timer.data.u32 = EPOLL_TIMERFD_PEER_HEARTBEAT;
    epoll_ctl_add(epoll, peer_heartbeat_timerfd, peer_heartbeat_timer);
}

Connection::~Connection() {
    cleanup();
}

void Connection::stop() {
    if (!thread.joinable()) {
        return;
    }

    assert((epoll != -1) && (stop_eventfd != -1));

    uint64_t signal = 1;
    if (write(stop_eventfd, &signal, sizeof(signal)) == -1) {
        throw_linux("write");
    }

    epoll_event event = {};
    if (epoll_wait(epoll, &event, 1, -1) == -1) {
        throw_linux("epoll_wait");
    }
}

void Connection::cleanup() {
    stop();
    close_fd(epoll);
    close_fd(stop_eventfd);
    close_fd(interrupt_socket_eventfd);
    close_fd(socket);
    close_fd(heartbeat_timerfd);
    close_fd(peer_heartbeat_timerfd);
}

void Connection::connect(sockaddr_in peer_address_, uint16_t mtu_) {
    if (!connection_manager->reset_connection_cooldown()) {
        print_warn(std::format("Not connecting to peer {} due to connection cooldown", sockaddr_in_to_string(peer_address_)));
        return;
    }

    mtu = mtu_;
    peer_address = peer_address_;

    if (::connect(socket, reinterpret_cast<sockaddr *>(&peer_address), sizeof(peer_address)) == -1) {
        throw_linux("connect");
    }

    print_info(std::format("Connected to peer: {}", sockaddr_in_to_string(peer_address)));

    status = Status::Connected;

    set_timerfd(heartbeat_timerfd, TIME_BETWEEN_HEARTBEATS);
    set_timerfd(peer_heartbeat_timerfd, TIMEOUT_DURATION);

    uint64_t interrupt_add = 1;
    if (write(interrupt_socket_eventfd, &interrupt_add, sizeof(interrupt_add)) != sizeof(interrupt_add)) {
        throw_linux("write");
    }

    Broadcast connection_payload;
    connection_payload.port = address.sin_port;
    connection_payload.mtu = mtu;

    // Send the connection's local port and shared MTU to the other client's connection socket.

    int result = 0;
    while (true) {
        if ((result = write(socket, reinterpret_cast<sockaddr *>(&connection_payload), sizeof(connection_payload))) == sizeof(connection_payload)) {
            print_verbose("Sent connection request to peer");
            break;
        } else if ((result == -1) && (errno != EWOULDBLOCK)) {
            throw_linux("write");
        } else {
            throw std::runtime_error(std::format("write wrote {} bytes out of {} bytes", result, sizeof(connection_payload)));
        }
    }

    message_manager->on_connected(mtu);
}

void Connection::prime(Receive_From_Resources &resources) {
    using enum Status;

    while (true) {
        switch (status) {
        case Connected: {
            print_verbose("Connected, so priming recv");
            resources.bytes_received = recv(socket, resources.buffer.data(), resources.buffer.size(), 0);
            if (resources.bytes_received >= 0) {
                print_verbose("Resetting peer heartbeat timer");
                set_timerfd(peer_heartbeat_timerfd, TIMEOUT_DURATION);
                handle(resources);
            } else if (resources.bytes_received == -1) {
                if (errno == EWOULDBLOCK) {
                    print_verbose("recv is pending");
                    return;
                } else {
                    throw_linux("recv");
                }
            } else {
                throw std::runtime_error("Invalid recv return value");
            }
            break;
        }
        case Listening: {
            print_verbose("Listening, so priming recvfrom");
            resources.bytes_received = recvfrom(socket, resources.buffer.data(), resources.buffer.size(), 0, reinterpret_cast<sockaddr *>(&resources.address), &resources.address_length);
            if (resources.bytes_received >= 0) {
                handle(resources);
            } else if (resources.bytes_received == -1) {
                if (errno == EWOULDBLOCK) {
                    print_verbose("recvfrom is pending");
                    return;
                } else {
                    throw_linux("recvfrom");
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
        if (resources.bytes_received == sizeof(uint64_t)) {
            if (!std::ranges::all_of(resources.buffer, [](std::byte value) { return value == std::byte(-1); })) {
                throw std::runtime_error("If a packet is 8 bytes expect it to be a heartbeat");
            }
        } else {
            print_debug(std::format("recv received {} bytes", resources.bytes_received));
            message_manager->receive(resources.buffer);
        }
        break;
    }
    case Listening: {
        print_verbose(std::format("Handling {} bytes while listening", resources.bytes_received));

        if (resources.buffer.size() != sizeof(Broadcast)) {
            throw std::runtime_error(std::format("Connection::receive: Received {} bytes while unconnected (expected {})", resources.buffer.size(), sizeof(Broadcast)));
        }

        Reader reader(resources.buffer);
        Broadcast broadcast;
        reader.get(&broadcast, sizeof(broadcast));

        sockaddr_in new_peer_address = resources.address;
        new_peer_address.sin_port = htons(broadcast.port);

        if (!connection_manager->reset_connection_cooldown()) {
            print_warn(std::format("Not connecting to {} because the connection cooldown has not expired", sockaddr_in_to_string(new_peer_address)));
            break;
        }

        peer_address = new_peer_address;
        mtu = broadcast.mtu;

        if (::connect(socket, reinterpret_cast<sockaddr *>(&peer_address), sizeof(peer_address)) == -1) {
            throw_linux("connect");
        }

        status = Status::Connected;

        set_timerfd(heartbeat_timerfd, TIME_BETWEEN_HEARTBEATS);
        set_timerfd(peer_heartbeat_timerfd, TIMEOUT_DURATION);

        print_debug(std::format("Passively connected to peer {}", sockaddr_in_to_string(new_peer_address)));

        message_manager->on_connected(mtu);

        break;
    }
    default:
        throw std::runtime_error("Invalid status for handling");
    }

    resources.reset();
}

void Connection::disconnect() {
    print_verbose("Calling application disconnect handler");

    application->on_disconnected();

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
        throw_linux("connect");
    }

    print_verbose("\tTurning timers off");

    cancel_timerfd(heartbeat_timerfd);
    cancel_timerfd(peer_heartbeat_timerfd);

    print_verbose("\tUpdating status on disconnect");

    status = Status::Listening;
}

void Connection::thread_function() {
    Receive_From_Resources resources(mtu);
    print_verbose("In connection thread function");
    prime(resources);
    while (true) {
        epoll_event event = {};
        if (epoll_wait(epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }

        switch (event.data.u32) {
        case EPOLL_SOCKET_IN:
            print_verbose("Socket received; priming to handle data");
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
        case EPOLL_EVENTFD_INTERRUPT_SOCKET: {
            uint64_t result = 0;
            if (read(interrupt_socket_eventfd, &result, sizeof(result)) == -1) {
                throw_linux("read");
            }
            continue;
        }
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
            throw_linux("send");
        } else {
            throw std::runtime_error(std::format("write sent {} bytes out of {} bytes", result, buffer.size()));
        }
    }
}

void Connection::send_heartbeat() {
    print_verbose("Sending heartbeat");
    std::vector<std::byte> packet(sizeof(uint64_t));
    std::ranges::fill(packet, std::byte(-1));
    send(packet);
    set_timerfd(heartbeat_timerfd, TIME_BETWEEN_HEARTBEATS);
}

Connection_Manager::Connection_Manager(struct Application *application) :
    connection(application),
    message_manager(&application->message_manager) {
    print_debug("Creating socket");

    if ((socket = ::socket(HINTS.ai_family, HINTS.ai_socktype | SOCK_NONBLOCK, HINTS.ai_protocol)) == -1) {
        throw_linux("socket");
    }

    int broadcast_option = 1;
    if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST, &broadcast_option, sizeof(broadcast_option)) == -1) {
        throw_linux("setsockopt");
    }

    print_debug("Creating synchronisation objects");

    if ((broadcast_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }
    if ((request_missing_packets_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }
    if ((connection_cooldown_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK)) == -1) {
        throw_linux("timerfd_create");
    }

    if ((shutdown_eventfd = eventfd(0, 0)) == -1) {
        throw_linux("eventfd");
    }

    if ((epoll = epoll_create1(0)) == -1) {
        throw_linux("epoll_create");
    }

    print_debug("Setting synchronisation object state");

    epoll_event shutdown_event = {};
    shutdown_event.events = EPOLLIN;
    shutdown_event.data.u32 = EPOLL_EVENT_SHUTDOWN;
    epoll_ctl_add(epoll, shutdown_eventfd, shutdown_event);
    epoll_event socket_readable_event = {};
    socket_readable_event.events = EPOLLIN | EPOLLET;
    socket_readable_event.data.u32 = EPOLL_SOCKET_READABLE;
    epoll_ctl_add(epoll, socket, socket_readable_event);
    epoll_event timer_broadcast_event = {};
    timer_broadcast_event.events = EPOLLIN;
    timer_broadcast_event.data.u32 = EPOLL_TIMER_BROADCAST;
    epoll_ctl_add(epoll, broadcast_timer, timer_broadcast_event);
    epoll_event timer_request_missing_packets_event = {};
    timer_request_missing_packets_event.events = EPOLLIN;
    timer_request_missing_packets_event.data.u32 = EPOLL_TIMER_REQUEST_MISSING_PACKETS;
    epoll_ctl_add(epoll, request_missing_packets_timer, timer_request_missing_packets_event);

    set_timerfd(broadcast_timer, BROADCAST_TIMER_PERIOD);
    set_timerfd(request_missing_packets_timer, REQUEST_MISSING_PACKETS_PERIOD);
}

Connection_Manager::~Connection_Manager() {
    cleanup();
}

void Connection_Manager::cleanup() {
    close_fd(broadcast_timer);
    close_fd(request_missing_packets_timer);
    close_fd(shutdown_eventfd);
    close_fd(socket);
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
        throw_linux("getifaddrs");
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
                throw_linux("inet_ntop");
            }

            print_debug(std::format("\tBinding to all local interfaces to use broadcast address {}", sockname_string.data()));

            if (bind(socket, reinterpret_cast<sockaddr *>(&bind_address), sizeof(bind_address)) == -1) {
                throw_linux("bind");
            }

            print_debug("\tConnected; getting MTU");

            ifreq broadcast_socket_info = {};
            std::memcpy(broadcast_socket_info.ifr_ifrn.ifrn_name, interface->ifa_name, strlen(interface->ifa_name));
            if (ioctl(socket, SIOCGIFMTU, &broadcast_socket_info) == -1) {
                throw_linux("ioctl");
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
            print_verbose(std::format("Sent {} bytes", packet_buffer.size()));
            break;
        } else if ((result == -1) && (errno != EWOULDBLOCK)) {
            throw_linux("sendto");
        } else {
            throw std::runtime_error(std::format("write sent {} bytes out of {} bytes", result, packet_buffer.size()));
        }
    }
}

void Connection_Manager::thread_function() {
    auto prime_recvfrom = [this](Receive_From_Resources &resources) {
        int result = 0;
        while (true) {
            result = ::recvfrom(socket, resources.buffer.data(), resources.buffer.size(), 0, reinterpret_cast<sockaddr *>(&resources.address), &resources.address_length);
            if (result >= 0) {
                if (resources.address == address) {
                    continue; // Ignore backwash from broadcasts.
                }

                print_debug(std::format("recvfrom received {} bytes", result));
                resources.buffer.resize(result);
                receive(resources);
                resources.reset();
            } else {
                if (errno == EWOULDBLOCK) {
                    break;
                } else {
                    throw_linux("recvfrom");
                }
            }
        }
    };

    print_debug("Connection_Manager::thread_function");
    Receive_From_Resources resources(mtu);
    prime_recvfrom(resources);
    while (true) {
        epoll_event event = {};
        if (epoll_wait(epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }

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

            reset_timer(broadcast_timer);

            Broadcast broadcast;
            broadcast.port = htons(connection.address.sin_port);
            broadcast.mtu = mtu;

            std::vector<std::byte> buffer(sizeof(Broadcast));
            Writer writer(buffer);
            writer.put(&broadcast, sizeof(broadcast));

            send(buffer);

            break;
        }
        case EPOLL_TIMER_REQUEST_MISSING_PACKETS:
            reset_timer(request_missing_packets_timer);

            message_manager->request_missing_packets();
            break;
        default:
            throw std::runtime_error(std::format("Unrecognised epoll data: {}", event.data.u32));
        }
    }

SHUTDOWN:;
    print_warn("Connection_Manager::thread_function: Finished");
}

void Connection_Manager::receive(Receive_From_Resources &resources) {
    if (resources.buffer.size() != sizeof(Broadcast)) {
        throw std::runtime_error(std::format("Unexpected buffer size on broadcast socket: {} bytes (expected {})", resources.buffer.size(), sizeof(Broadcast)));
    }

    if (resources.address.sin_family != AF_INET) {
        throw std::runtime_error("Non-IPv4 broadcast received?");
    }

    Reader reader(resources.buffer);
    Broadcast broadcast;
    reader.get(&broadcast, sizeof(broadcast));

    if (address > resources.address) {
        sockaddr_in peer_address = resources.address;
        peer_address.sin_port = htons(broadcast.port);

        // Connect.

        uint16_t minimum_mtu = std::min(broadcast.mtu, mtu);
        connection.connect(peer_address, minimum_mtu);
    } else {
        print_verbose(std::format("Not connecting to peer {} on port {} as their address is higher", sockaddr_in_to_string(resources.address), broadcast.port));
    }
}

bool Connection_Manager::reset_connection_cooldown() {
    itimerspec current_connection_cooldown = {};
    if (timerfd_gettime(connection_cooldown_timer, &current_connection_cooldown) == -1) {
        throw_linux("timerfd_gettime");
    }

    if ((current_connection_cooldown.it_value.tv_nsec != 0) || (current_connection_cooldown.it_value.tv_sec != 0)) {
        return false;
    }

    // Set connection cooldown.

    itimerspec connection_cooldown = {};
    connection_cooldown.it_value = get_timespec(CONNECTION_COOLDOWN);
    print_debug(std::format("Arming timer with {} ns", connection_cooldown.it_value.tv_nsec));
    if (timerfd_settime(connection_cooldown_timer, 0, &connection_cooldown, nullptr) == -1) {
        throw_linux("timerfd_settime");
    }

    return true;
}

bool Connection_Manager::connected() const {
    return connection.status == Connection::Status::Connected;
}