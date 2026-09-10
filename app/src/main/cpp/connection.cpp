#include "connection.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <linux/in.h>

#include "utility.hpp"

#include <sys/epoll.h>
#include <sys/eventfd.h>

static constexpr size_t packet_size = 1'384;

void Connection::start(std::string port_) {
    if (started) {
        throw std::runtime_error("Connection is already started");
    } else {
        started = true;
    }
    port = port_;
    thread = std::thread(&Connection::thread_function, this);
}

[[nodiscard]] std::vector<std::byte> Connection::read_packet(int sock) {
    std::vector<std::byte> buffer(packet_size);
    buffer.resize(0);
    while (true) {
        int bytes_read = read(sock, buffer.data() + buffer.size(), packet_size - buffer.size());
        if (bytes_read > 0) {
            print_debug("Read %d bytes from packet for socket", bytes_read);
            buffer.resize(buffer.size() + bytes_read);
        } else if (bytes_read == -1) {
            switch (errno) {
            case EAGAIN:
                break;
            default:
                throw_linux("read");
            }
        }
    }

    print_info("Finished reading buffer with %zu bytes from packet", buffer.size());

    return buffer;
}

void Connection::receive_loop() {
    print_info("Entering receive loop");

    while (true) {
        epoll_event event = {};
        if (epoll_wait(recv_epoll, &event, 1, -1) == -1) {
            throw_linux("epoll_wait");
        }
        switch (event.data.u32) {
        case EPOLL_EVENT_SHUTDOWN:
            break;
        case EPOLL_EVENT_CLIENT: {
            print_debug("Received from client");
            std::vector<std::byte> packet = read_packet(client_socket);
            break;
        }
        case EPOLL_EVENT_HANDSHAKE: {
            print_debug("Received on handshake socket");
            std::vector<std::byte> packet = read_packet(handshake_socket);
            break;
        }
        default:
            throw std::runtime_error(std::format("Unexpected epoll event user data: {}", event.data.u32));
        }
    }

    print_info("Receive loop finished");
}

void Connection::thread_function() {
    print_info("Network thread started");

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    hints.ai_flags = AI_PASSIVE;

    print_debug("Creating socket");

    handshake_socket = socket(hints.ai_family, hints.ai_socktype | SOCK_NONBLOCK, hints.ai_protocol);
    if (handshake_socket == -1) {
        throw_linux("socket");
    }

    print_debug("Getting address info");

    addrinfo *address_info = nullptr;
    if (getaddrinfo(nullptr, port.c_str(), &hints, &address_info) != 0) {
        throw_linux("getaddrinfo");
    }

    print_debug("Binding socket");

    sockaddr_in address = {};
    std::memcpy(&address, address_info->ai_addr, sizeof(sockaddr_in));
    if (bind(handshake_socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == -1) {
        throw_linux("bind");
    }

    print_debug("Receiving on handshake socket");

    std::vector<std::byte> receive_buffer(packet_size);
    socklen_t source_address_size = sizeof(source_address);
    int recvfrom_result = recvfrom(handshake_socket, receive_buffer.data(), receive_buffer.size(), 0, &source_address, &source_address_size);
    if (recvfrom_result > 0) {
        print_debug("Received %d bytes", recvfrom_result);
    } else if (recvfrom_result == 0) {
        throw std::runtime_error("Did not expect socket shutdown");
    } else {
        throw_linux("recvfrom");
    }

    print_debug("Creating client socket");

    addrinfo client_hints = hints;
    client_hints.ai_flags = 0;
    client_socket = socket(client_hints.ai_family, client_hints.ai_socktype | SOCK_NONBLOCK, client_hints.ai_protocol);
    if (client_socket == -1) {
        throw_linux("socket");
    }

    {
        epoll_event shutdown_event = { .data.u32 = EPOLL_EVENT_SHUTDOWN };
        epoll_event handshake_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_HANDSHAKE };
        epoll_event client_readable = { .events = EPOLLIN | EPOLLET, .data.u32 = EPOLL_EVENT_CLIENT };
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, shutdown_eventfd, &shutdown_event) == -1) { throw_linux("epoll_ctl"); }
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, handshake_socket, &handshake_readable) == -1) { throw_linux("epoll_ctl"); }
        if (epoll_ctl(recv_epoll, EPOLL_CTL_ADD, client_socket, &client_readable) == -1) { throw_linux("epoll_ctl"); }
    }

    print_debug("Connecting client socket");

    if (connect(client_socket, &source_address, sizeof(source_address)) == -1) {
        throw_linux("connect");
    }

    print_debug("Getting client socket local address");

    sockaddr_in sockname = {};
    socklen_t sockname_length = sizeof(sockname);
    if (getsockname(client_socket, reinterpret_cast<sockaddr *>(&sockname), &sockname_length) != 0) {
        throw_linux("getsockname");
    }

    if (sockname.sin_family != AF_INET) {
        throw std::runtime_error("Expected IPv4 address");
    }

    std::vector<char> sockname_string(INET_ADDRSTRLEN);
    if (inet_ntop(client_hints.ai_family, &sockname_length, sockname_string.data(), static_cast<socklen_t>(sockname_string.size())) == NULL) {
        throw_linux("inet_ntop");
    }

    print_debug("Client socket local address is %s", sockname_string.data());

    short local_port = ntohs(sockname.sin_port);
    print_debug("Sending local port %hd", local_port);

    if (send(client_socket, &local_port, sizeof(local_port), 0) == -1) {
        throw_linux("send");
    }

    receive_loop();
}

void Connection::stop() {
    if (thread.joinable()) {
        thread.join();
    }
}

Connection::Connection() {
    try {
        if ((shutdown_eventfd = eventfd(0, 0)) == -1) {
            throw_linux("eventfd");
        }
        if ((recv_epoll = epoll_create1(0)) == -1) {
            throw_linux("epoll_create");
        }
        if (sem_init(&send_sem, 0, 0) == -1) {
            throw_linux("sem_init");
            send_sem_init = true;
        }
        if (sem_init(&recv_sem, 0, 0) == -1) {
            throw_linux("sem_init");
            recv_sem_init = true;
        }
    } catch (std::exception e) {
        cleanup();
        throw;
    }
}

void Connection::cleanup() noexcept {
    if (shutdown_eventfd != -1) {
        close(shutdown_eventfd);
        shutdown_eventfd = -1;
    }
    if (recv_epoll != -1) {
        close(recv_epoll);
        recv_epoll = -1;
    }
    if (send_sem_init) {
        sem_destroy(&send_sem);
        send_sem_init = false;
    }
    if (recv_sem_init) {
        sem_destroy(&recv_sem);
        recv_sem_init = false;
    }
}

Connection::~Connection() {
    cleanup();
}