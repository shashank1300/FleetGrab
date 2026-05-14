#pragma once
#include <string>
#include <mutex>

class WAL {
private:
    int fd;
    std::mutex wal_mutex;

public:
    WAL(const std::string& log_path);
    ~WAL();

    // Appends a metadata record proving a chunk was successfully saved
    bool append_commit(const std::string& device_id, const std::string& chunk_path, size_t bytes);
};
