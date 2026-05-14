#pragma once
#include <vector>
#include <string>
#include <unordered_map>
#include <memory>
#include "object_writer.h" 
#include "wal.h"
#include "protocol.h"

// What is the socket currently doing?
enum class ReadState {
    EXPECTING_HEADER,
    EXPECTING_PAYLOAD
};

// Track the state for a specific camera connection
struct ConnectionState {
    ReadState state = ReadState::EXPECTING_HEADER;
    FrameHeader current_header;
    size_t payload_bytes_received = 0;
};

class NetworkServer {
private:
    int server_fd;
    int epoll_fd;
    int port;
    
    WAL metadata_wal; 

    // ROUTING: Map a device_id to its specific SSD writer
    std::unordered_map<std::string, std::shared_ptr<ObjectWriter>> active_writers;
    
    // STATE: Map a network socket (FD) to its current read state
    std::unordered_map<int, ConnectionState> connection_states;

    void make_socket_non_blocking(int sockfd);
    
    // Helper to get or create a writer for a specific camera
    std::shared_ptr<ObjectWriter> get_or_create_writer(const std::string& device_id);

public:
    NetworkServer(int listen_port); // We no longer hardcode the output file!
    ~NetworkServer();

    void run();
};
