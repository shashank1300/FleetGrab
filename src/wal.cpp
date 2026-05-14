#include "wal.h"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <chrono>
#include <stdexcept>
#include <zlib.h> 

WAL::WAL(const std::string& log_path) {
    // O_APPEND: Always write to the absolute end of the file.
    // O_DSYNC: Force hardware-level flush for crash consistency.
    fd = open(log_path.c_str(), O_CREAT | O_WRONLY | O_APPEND | O_DSYNC, 0644);
    if (fd < 0) {
        throw std::runtime_error("Failed to open WAL file");
    }
    std::cout << "[WAL] Crash-consistent Write-Ahead Log initialized.\n";
}

WAL::~WAL() {
    if (fd >= 0) {
        close(fd);
    }
}

bool WAL::append_commit(const std::string& device_id, const std::string& chunk_path, size_t bytes) {
    auto now = std::chrono::system_clock::now().time_since_epoch().count();
    
    // 1. Build the core payload
    std::string payload = std::to_string(now) + "," + device_id + "," + chunk_path + "," + std::to_string(bytes) + ",COMMITTED";
    
    // 2. Calculate CRC32 of the payload
    uint32_t crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef*)payload.data(), payload.size());
    
    // 3. Append the CRC and the newline
    std::string log_entry = payload + "," + std::to_string(crc) + "\n";
    
    std::lock_guard<std::mutex> lock(wal_mutex);
    ssize_t written = write(fd, log_entry.c_str(), log_entry.length());
    
    return written == log_entry.length();
}
