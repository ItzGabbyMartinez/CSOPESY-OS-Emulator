#include "memory.h"
#include "config.h"

#include <stdexcept>

// Global memory manager instance
MemoryManager memoryManager;

void MemoryManager::initialize(
    unsigned int totalMem,
    unsigned int memPerFrame)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    // Prevent resetting memory while the OS is running
    if (initialized) {
        throw std::logic_error(
            "Memory manager is already initialized."
        );
    }

    // Validate memory sizes using our existing config helper
    if (!isValidMemorySize(totalMem) ||
        !isValidMemorySize(memPerFrame)) {
        throw std::invalid_argument(
            "Invalid memory size."
        );
    }

    if (memPerFrame > totalMem) {
        throw std::invalid_argument(
            "Frame size cannot exceed total memory."
        );
    }

    // Calculate the total number of physical frames
    unsigned int numFrames = totalMem / memPerFrame;

    // Preallocate physical memory and initialize bytes to zero
    physicalMemory.assign(totalMem, 0);

    // Initialize all frames as unoccupied
    frameTable.assign(numFrames, MemoryFrame{});

    totalMemory = totalMem;
    frameSize = memPerFrame;

    // Initialize paging statistics
    pageFaults = 0;
    pagesPagedIn = 0;
    pagesPagedOut = 0;

    initialized = true;
}

bool MemoryManager::isInitialized() const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    return initialized;
}

MemoryStats MemoryManager::getStats() const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    MemoryStats stats;

    stats.totalMemory = totalMemory;
    stats.frameSize = frameSize;

    stats.totalFrames =
        static_cast<unsigned int>(frameTable.size());

    // Count occupied physical frames
    for (const MemoryFrame& frame : frameTable) {
        if (frame.occupied) {
            stats.usedFrames++;
        }
    }

    stats.freeFrames =
        stats.totalFrames - stats.usedFrames;

    // Calculate memory usage in bytes
    stats.usedMemory = stats.usedFrames * frameSize;

    stats.freeMemory =
        stats.totalMemory - stats.usedMemory;

    // Paging statistics
    stats.pageFaults = pageFaults;
    stats.pagesPagedIn = pagesPagedIn;
    stats.pagesPagedOut = pagesPagedOut;

    return stats;
}