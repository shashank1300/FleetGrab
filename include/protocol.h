#pragma once
#include <cstdint>

// Force the compiler to use 1-byte alignment (no hidden padding)
#pragma pack(push, 1) 

struct FrameHeader {
    char device_id[16];    // e.g., "uvc_01\0" (Fixed size so we don't send pointers)
    uint64_t timestamp;    // UNIX epoch in milliseconds
    uint32_t payload_size; // Exact number of video bytes that will follow this header
    uint32_t header_crc;   // CRC32 of the above 3 fields to ensure network integrity
};

#pragma pack(pop)
