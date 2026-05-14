#pragma once
#include <liburing.h>
#include <string>
#include <vector>
#include <cstdint>

class ObjectWriter {
private:
    struct io_uring ring;
    int fd;
    std::string filepath;
    off_t current_offset;

public:
    // Constructor
    ObjectWriter(const std::string& path);
    
    // Destructor
    ~ObjectWriter();

    // Write a chunk of data asynchronously
    bool write_chunk_direct(const uint8_t* data, size_t length);
};
