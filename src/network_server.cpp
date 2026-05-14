#include "network_server.h"
#include "wal.h"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>

#define MAX_EVENTS 64
#define BUFFER_SIZE 4096 // 4KB chunks matching our SSD block size!

// Initialize the disk_writer in the constructor initialization list
NetworkServer::NetworkServer(int listen_port, const std::string& output_file) 
    : port(listen_port), disk_writer(output_file), metadata_wal("../data/fleetlog.wal") {
    
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == 0) throw std::runtime_error("Socket creation failed");

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt));

    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        throw std::runtime_error("Bind failed");
    }

    if (listen(server_fd, SOMAXCONN) < 0) throw std::runtime_error("Listen failed");

    make_socket_non_blocking(server_fd);

    epoll_fd = epoll_create1(0);
    if (epoll_fd == -1) throw std::runtime_error("epoll_create1 failed");

    struct epoll_event event;
    event.data.fd = server_fd;
    event.events = EPOLLIN | EPOLLET;
    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &event);

    std::cout << "[Network] Server listening on port " << port << "...\n";
}

NetworkServer::~NetworkServer() {
    close(server_fd);
    close(epoll_fd);
}

void NetworkServer::make_socket_non_blocking(int sockfd) {
    int flags = fcntl(sockfd, F_GETFL, 0);
    fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
}

void NetworkServer::run() {
    struct epoll_event events[MAX_EVENTS];

    while (true) {
        int n_events = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);

        for (int i = 0; i < n_events; i++) {
            if (events[i].data.fd == server_fd) {
                struct sockaddr_in client_addr;
                socklen_t client_len = sizeof(client_addr);
                int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
                
                if (client_fd > 0) {
                    make_socket_non_blocking(client_fd);
                    struct epoll_event client_event;
                    client_event.data.fd = client_fd;
                    client_event.events = EPOLLIN | EPOLLET;
                    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &client_event);
                    std::cout << "[Network] New UVC Camera connected! (FD: " << client_fd << ")\n";
                }
            } else {
                int client_fd = events[i].data.fd;
                uint8_t buffer[BUFFER_SIZE];
                
                // The Drain Loop: Keep reading until the kernel says "EAGAIN"
                while (true) {
                    ssize_t bytes_read = read(client_fd, buffer, sizeof(buffer));
                    
                    if (bytes_read > 0) {
                        if (disk_writer.write_chunk_direct(buffer, bytes_read)) {
                            metadata_wal.append_commit("uvc_01", "../data/live_ingestion.bin", bytes_read);
                        } else {
                            std::cerr << "[Error] Failed to write chunk to disk.\n";
                        }
                    } else if (bytes_read == 0) {
                        // Client gracefully disconnected
                        std::cout << "[Network] Camera disconnected. (FD: " << client_fd << ")\n";
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, nullptr); // Explicitly remove from watch list
                        close(client_fd);
                        break;
                    } else {
                        // bytes_read < 0
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            // We have successfully drained the kernel buffer. Wait for the next epoll trigger.
                            break;
                        }
                        // A real network error occurred
                        std::cerr << "[Network] Error on FD " << client_fd << ": " << strerror(errno) << "\n";
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, nullptr);
                        close(client_fd);
                        break;
                    }
                }
            }
        }
    }
}
