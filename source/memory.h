#pragma once

#include <cstdint>
#include <vector>
#include <mutex>

// Information about each physical memory frame
struct MemoryFrame {
    bool occupied = false;
    int processId = -1;
    int pageNumber = -1;
};

// Memory statistics for reporting
struct MemoryStats {
    unsigned int totalMemory = 0;
    unsigned int usedMemory = 0;
    unsigned int freeMemory = 0;

    unsigned int frameSize = 0;
    unsigned int totalFrames = 0;
    unsigned int usedFrames = 0;
    unsigned int freeFrames = 0;

    uint64_t pageFaults = 0;
    uint64_t pagesPagedIn = 0;
    uint64_t pagesPagedOut = 0;
};

class MemoryManager {
private:
    // Physical memory represented as actual bytes
    std::vector<uint8_t> physicalMemory;

    // Information about each physical frame
    std::vector<MemoryFrame> frameTable;

    unsigned int totalMemory = 0;
    unsigned int frameSize = 0;

    uint64_t pageFaults = 0;
    uint64_t pagesPagedIn = 0;
    uint64_t pagesPagedOut = 0;

    bool initialized = false;

    // Protect shared memory from multiple CPU workers
    mutable std::mutex memoryMutex;

public:
    // Initialize physical memory
    void initialize(unsigned int totalMem,
                    unsigned int memPerFrame);

    // Check whether memory has been initialized
    bool isInitialized() const;

    // Retrieve memory statistics
    MemoryStats getStats() const;
};

// Shared memory manager instance
extern MemoryManager memoryManager;