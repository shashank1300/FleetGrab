#include "object_writer.h"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <cstdlib>
#include <cstring>

ObjectWriter::ObjectWriter(const std::string& path) : filepath(path), current_offset(0) {
    // Initialize io_uring with a queue depth of 64
    int ret = io_uring_queue_init(64, &ring, 0);
    if (ret < 0) {
        throw std::runtime_error("Failed to initialize io_uring: " + std::string(strerror(-ret)));
    }

    // Open the file. 
    // O_CREAT: Create if it doesn't exist
    // O_WRONLY: Write only
    // O_DIRECT: Bypass OS Page Cache)
    fd = open(filepath.c_str(), O_CREAT | O_WRONLY | O_DIRECT, 0644);
    if (fd < 0) {
        io_uring_queue_exit(&ring);
        throw std::runtime_error("Failed to open file with O_DIRECT: " + std::string(strerror(errno)));
    }
    
    std::cout << "[ObjectWriter] Ready to stream directly to SSD: " << filepath << "\n";
}

ObjectWriter::~ObjectWriter() {
    if (fd >= 0) {
        close(fd);
    }
    io_uring_queue_exit(&ring);
}

bool ObjectWriter::write_chunk_direct(const uint8_t* data, size_t length) {
    // Hardware Alignment Calculation (Round up to nearest 4096 bytes)
    size_t block_size = 4096;
    size_t aligned_length = ((length + block_size - 1) / block_size) * block_size;

    // Allocate block-aligned memory
    void* aligned_buffer = nullptr;
    if (posix_memalign(&aligned_buffer, block_size, aligned_length) != 0) {
        std::cerr << "Memory alignment failed!\n";
        return false;
    }

    // Copy payload into the aligned buffer (and pad the rest with zeros)
    memset(aligned_buffer, 0, aligned_length);
    memcpy(aligned_buffer, data, length);

    // Get a Submission Queue Entry (SQE) from the ring
    struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
    if (!sqe) {
        std::cerr << "Submission queue is full!\n";
        free(aligned_buffer);
        return false;
    }

    // Prepare the write operation
    io_uring_prep_write(sqe, fd, aligned_buffer, aligned_length, current_offset);

    // Submit the request to the kernel
    io_uring_submit(&ring);
    std::cout << "[io_uring] Submitted " << aligned_length << " bytes to NVMe.\n";

    // Wait for the hardware to confirm the write is complete (CQE)
    struct io_uring_cqe *cqe;
    int ret = io_uring_wait_cqe(&ring, &cqe);
    if (ret < 0) {
        std::cerr << "Error waiting for completion: " << strerror(-ret) << "\n";
        free(aligned_buffer);
        return false;
    }

    // Check if the write was successful
    if (cqe->res < 0) {
        std::cerr << "Async write failed: " << strerror(-cqe->res) << "\n";
        io_uring_cqe_seen(&ring, cqe);
        free(aligned_buffer);
        return false;
    }

    // Check if the write was successful
    if (cqe->res < 0) {
        std::cerr << "Async write failed: " << strerror(-cqe->res) << "\n";
        io_uring_cqe_seen(&ring, cqe);
        free(aligned_buffer);
        return false;
    }

    // Assert we didn't get a partial write
    if ((size_t)cqe->res != aligned_length) {
        std::cerr << "[Warning] Partial write! Expected " << aligned_length << " got " << cqe->res << "\n";
    }

    // Advance by the aligned length to ensure the NEXT write starts on a 4096-byte boundary
    current_offset += aligned_length; 
    
    io_uring_cqe_seen(&ring, cqe);
    free(aligned_buffer);
    
    return true;
}
