#pragma once

#include <cstdint>
#include <vector>
#include <mutex>
#include <unordered_map>
#include "backingstore.h"
#include <deque>

// Information about each physical memory frame
struct MemoryFrame {
    bool occupied = false;
    int processId = -1;
    int pageNumber = -1;
};

struct PageTableEntry {
    bool present = false;
    int frameNumber = -1;
    bool inBackingStore = false;
};

struct ProcessMemory {
    unsigned int memorySize = 0;
    std::vector<PageTableEntry> pageTable;
};

enum class MemoryAccessStatus {
    SUCCESS,
    NOT_INITIALIZED,
    PROCESS_NOT_FOUND,
    INVALID_ADDRESS,
    PAGE_FAULT,
    NO_FREE_FRAME,
    BACKING_STORE_ERROR
};

struct AddressTranslation {
    MemoryAccessStatus status =
        MemoryAccessStatus::INVALID_ADDRESS;

    unsigned int pageNumber = 0;
    unsigned int offset = 0;

    int frameNumber = -1;
    unsigned int physicalAddress = 0;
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

// MO2 - Individual process memory statistics
struct ProcessMemoryStats {
    bool exists = false;

    unsigned int virtualMemory = 0;
    unsigned int physicalMemory = 0;

    unsigned int totalPages = 0;
    unsigned int residentPages = 0;
    unsigned int swappedPages = 0;
    unsigned int untouchedPages = 0;
};

class MemoryManager {
private:
    // Physical memory represented as actual bytes
    std::vector<uint8_t> physicalMemory;

    // Information about each physical frame
    std::vector<MemoryFrame> frameTable;

    std::unordered_map<int, ProcessMemory> processTable;

    unsigned int totalMemory = 0;
    unsigned int frameSize = 0;

    uint64_t pageFaults = 0;
    uint64_t pagesPagedIn = 0;
    uint64_t pagesPagedOut = 0;

    bool initialized = false;

    // Protect shared memory from multiple CPU workers
    mutable std::mutex memoryMutex;

    // MO2 - Physical frame allocation
    int findFreeFrame() const;

    // MO2 - Backing store and FIFO replacement
    BackingStore backingStore;
    std::deque<int> fifoQueue;

    // MO2 - Internal memory access helpers (caller must already hold memoryMutex)
    MemoryAccessStatus handlePageFaultLocked(
        int processId,
        unsigned int virtualAddress
    );

    MemoryAccessStatus validateAccessLocked(
        int processId,
        unsigned int virtualAddress,
        unsigned int accessSize
    ) const;

    MemoryAccessStatus resolveAddressLocked(
        int processId,
        unsigned int virtualAddress,
        unsigned int& physicalAddress
    );

public:
    // Initialize physical memory
    void initialize(unsigned int totalMem,
                    unsigned int memPerFrame);

    // Check whether memory has been initialized
    bool isInitialized() const;

    // MO2 - Virtual memory management
    bool registerProcess(int processId, unsigned int memorySize);

    bool hasProcess(int processId) const;

    unsigned int getProcessMemorySize(int processId) const;

    unsigned int getProcessPageCount(int processId) const;

    bool isPagePresent(int processId, unsigned int pageNumber) const;

    // MO2 - Address translation and demand paging
    AddressTranslation translateAddress(
        int processId,
        unsigned int virtualAddress
    ) const;

    MemoryAccessStatus handlePageFault(
        int processId,
        unsigned int virtualAddress
    );

    explicit MemoryManager(
        const std::string& backingStorePath =
            "csopesy-backing-store.txt"
    );

    // MO2 - 16-bit memory operations
    MemoryAccessStatus readMemory(
        int processId,
        unsigned int virtualAddress,
        uint16_t& value
    );

    MemoryAccessStatus writeMemory(
        int processId,
        unsigned int virtualAddress,
        uint16_t value
    );

    // MO2 - Process memory deallocation
    bool releaseProcess(int processId);

    // Retrieve memory statistics
    MemoryStats getStats() const;

    // Retrieve individual process memory statistics
    ProcessMemoryStats getProcessStats(int processId) const;

};

// Shared memory manager instance
extern MemoryManager memoryManager;