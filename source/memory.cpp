#include "memory.h"
#include "config.h"
#include <utility>

#include <stdexcept>
#include <algorithm>

// Global memory manager instance
MemoryManager memoryManager;

MemoryManager::MemoryManager(
    const std::string& backingStorePath)
    : backingStore(backingStorePath)
{
}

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

    // Initialize backing store
    if (!backingStore.initialize()) {
        throw std::runtime_error(
            "Failed to initialize backing store."
        );
    }

    // Initialize FIFO replacement queue
    fifoQueue.clear();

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

bool MemoryManager::registerProcess(
    int processId,
    unsigned int memorySize)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    if (!initialized)
        return false;

    if (processId < 0)
        return false;

    if (!isValidMemorySize(memorySize))
        return false;

    // Prevent duplicate process registration
    if (processTable.find(processId) != processTable.end())
        return false;

    // Calculate number of virtual pages
    unsigned int numPages =
        (memorySize + frameSize - 1) / frameSize;

    ProcessMemory processMemory;

    processMemory.memorySize = memorySize;

    processMemory.pageTable.resize(numPages);

    processTable.emplace(processId, std::move(processMemory));

    return true;
}

bool MemoryManager::hasProcess(int processId) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    return processTable.find(processId) != processTable.end();
}

unsigned int MemoryManager::getProcessMemorySize(
    int processId) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return 0;

    return it->second.memorySize;
}

unsigned int MemoryManager::getProcessPageCount(
    int processId) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return 0;

    return static_cast<unsigned int>(
        it->second.pageTable.size()
    );
}

bool MemoryManager::isPagePresent(
    int processId,
    unsigned int pageNumber) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return false;

    if (pageNumber >= it->second.pageTable.size())
        return false;

    return it->second.pageTable[pageNumber].present;
}

int MemoryManager::findFreeFrame() const
{
    for (unsigned int i = 0; i < frameTable.size(); i++) {
        if (!frameTable[i].occupied) {
            return static_cast<int>(i);
        }
    }

    return -1;
}

AddressTranslation MemoryManager::translateAddress(
    int processId,
    unsigned int virtualAddress) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    AddressTranslation result;

    if (!initialized) {
        result.status = MemoryAccessStatus::NOT_INITIALIZED;
        return result;
    }

    auto it = processTable.find(processId);

    if (it == processTable.end()) {
        result.status = MemoryAccessStatus::PROCESS_NOT_FOUND;
        return result;
    }

    const ProcessMemory& processMemory = it->second;

    // Validate virtual address
    if (virtualAddress >= processMemory.memorySize) {
        result.status = MemoryAccessStatus::INVALID_ADDRESS;
        return result;
    }

    // Calculate page number and offset
    result.pageNumber = virtualAddress / frameSize;
    result.offset = virtualAddress % frameSize;

    const PageTableEntry& page =
        processMemory.pageTable[result.pageNumber];

    // Page is not loaded into physical memory
    if (!page.present) {
        result.status = MemoryAccessStatus::PAGE_FAULT;
        return result;
    }

    result.frameNumber = page.frameNumber;

    // Calculate physical address
    result.physicalAddress =
        static_cast<unsigned int>(page.frameNumber)
        * frameSize + result.offset;

    result.status = MemoryAccessStatus::SUCCESS;

    return result;
}


MemoryAccessStatus MemoryManager::handlePageFault(
    int processId,
    unsigned int virtualAddress)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    return handlePageFaultLocked(
        processId,
        virtualAddress
    );
}

MemoryAccessStatus MemoryManager::handlePageFaultLocked(
    int processId,
    unsigned int virtualAddress)
{
    if (!initialized)
        return MemoryAccessStatus::NOT_INITIALIZED;

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return MemoryAccessStatus::PROCESS_NOT_FOUND;

    ProcessMemory& processMemory = it->second;

    if (virtualAddress >= processMemory.memorySize)
        return MemoryAccessStatus::INVALID_ADDRESS;

    unsigned int pageNumber =
        virtualAddress / frameSize;

    PageTableEntry& page =
        processMemory.pageTable[pageNumber];

    // Page is already loaded
    if (page.present)
        return MemoryAccessStatus::SUCCESS;

    pageFaults++;

    // Prepare requested page contents
    std::vector<uint8_t> pageData(frameSize, 0);

    bool restoringPage = page.inBackingStore;

    // Restore previously evicted page
    if (restoringPage) {

        if (!backingStore.loadPage(
                processId,
                pageNumber,
                pageData)) {
            return MemoryAccessStatus::BACKING_STORE_ERROR;
        }

        if (pageData.size() != frameSize) {
            return MemoryAccessStatus::BACKING_STORE_ERROR;
        }
    }

    // Find available physical frame
    int targetFrame = findFreeFrame();

    bool evicting = targetFrame == -1;

    int victimProcessId = -1;
    int victimPageNumber = -1;

    // No free frames: select FIFO victim
    if (evicting) {

        if (fifoQueue.empty())
            return MemoryAccessStatus::NO_FREE_FRAME;

        targetFrame = fifoQueue.front();

        const MemoryFrame& victim =
            frameTable[targetFrame];

        victimProcessId = victim.processId;
        victimPageNumber = victim.pageNumber;

        unsigned int victimStart =
            static_cast<unsigned int>(targetFrame)
            * frameSize;

        // Copy victim page contents
        std::vector<uint8_t> victimData(
            physicalMemory.begin() + victimStart,
            physicalMemory.begin() + victimStart + frameSize
        );

        // Save victim page before overwriting its frame
        if (!backingStore.savePage(
                victimProcessId,
                static_cast<unsigned int>(victimPageNumber),
                victimData)) {
            return MemoryAccessStatus::BACKING_STORE_ERROR;
        }
    }

    // Remove restored page from backing store
    if (restoringPage) {

        if (!backingStore.removePage(
                processId,
                pageNumber)) {
            return MemoryAccessStatus::BACKING_STORE_ERROR;
        }
    }

    // Update evicted page information
    if (evicting) {

        PageTableEntry& victimPage =
            processTable.at(victimProcessId)
                .pageTable[victimPageNumber];

        victimPage.present = false;
        victimPage.frameNumber = -1;
        victimPage.inBackingStore = true;

        fifoQueue.pop_front();

        pagesPagedOut++;
    }

    // Calculate target physical address
    unsigned int startAddress =
        static_cast<unsigned int>(targetFrame)
        * frameSize;

    // Load requested page into physical memory
    std::copy(
        pageData.begin(),
        pageData.end(),
        physicalMemory.begin() + startAddress
    );

    // Update physical frame table
    frameTable[targetFrame].occupied = true;
    frameTable[targetFrame].processId = processId;
    frameTable[targetFrame].pageNumber =
        static_cast<int>(pageNumber);

    // Update requested page table entry
    page.present = true;
    page.frameNumber = targetFrame;
    page.inBackingStore = false;

    // Newly loaded page becomes newest FIFO entry
    fifoQueue.push_back(targetFrame);

    pagesPagedIn++;

    return MemoryAccessStatus::SUCCESS;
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

MemoryAccessStatus MemoryManager::validateAccessLocked(
    int processId,
    unsigned int virtualAddress,
    unsigned int accessSize) const
{
    if (!initialized)
        return MemoryAccessStatus::NOT_INITIALIZED;

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return MemoryAccessStatus::PROCESS_NOT_FOUND;

    unsigned int memorySize =
        it->second.memorySize;

    // Validate the entire memory access
    if (accessSize == 0 ||
        accessSize > memorySize ||
        virtualAddress > memorySize - accessSize) {

        return MemoryAccessStatus::INVALID_ADDRESS;
    }

    return MemoryAccessStatus::SUCCESS;
}

MemoryAccessStatus MemoryManager::resolveAddressLocked(
    int processId,
    unsigned int virtualAddress,
    unsigned int& physicalAddress)
{
    MemoryAccessStatus status =
        handlePageFaultLocked(
            processId,
            virtualAddress
        );

    if (status != MemoryAccessStatus::SUCCESS)
        return status;

    unsigned int pageNumber =
        virtualAddress / frameSize;

    unsigned int offset =
        virtualAddress % frameSize;

    const PageTableEntry& page =
        processTable.at(processId)
            .pageTable[pageNumber];

    physicalAddress =
        static_cast<unsigned int>(page.frameNumber)
        * frameSize + offset;

    return MemoryAccessStatus::SUCCESS;
}

MemoryAccessStatus MemoryManager::readMemory(
    int processId,
    unsigned int virtualAddress,
    uint16_t& value)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    MemoryAccessStatus status =
        validateAccessLocked(
            processId,
            virtualAddress,
            2
        );

    if (status != MemoryAccessStatus::SUCCESS)
        return status;

    uint16_t result = 0;

    // Read both bytes independently
    for (unsigned int i = 0; i < 2; i++) {

        unsigned int physicalAddress;

        status = resolveAddressLocked(
            processId,
            virtualAddress + i,
            physicalAddress
        );

        if (status != MemoryAccessStatus::SUCCESS)
            return status;

        result |= static_cast<uint16_t>(
            physicalMemory[physicalAddress]
        ) << (8 * i);
    }

    value = result;

    return MemoryAccessStatus::SUCCESS;
}

MemoryAccessStatus MemoryManager::writeMemory(
    int processId,
    unsigned int virtualAddress,
    uint16_t value)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    MemoryAccessStatus status =
        validateAccessLocked(
            processId,
            virtualAddress,
            2
        );

    if (status != MemoryAccessStatus::SUCCESS)
        return status;

    // Write both bytes independently
    for (unsigned int i = 0; i < 2; i++) {

        unsigned int physicalAddress;

        status = resolveAddressLocked(
            processId,
            virtualAddress + i,
            physicalAddress
        );

        if (status != MemoryAccessStatus::SUCCESS)
            return status;

        physicalMemory[physicalAddress] =
            static_cast<uint8_t>(
                (value >> (8 * i)) & 0xFF
            );
    }

    return MemoryAccessStatus::SUCCESS;
}


bool MemoryManager::releaseProcess(int processId)
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    if (!initialized)
        return false;

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return false;

    // Remove all stored pages belonging to the process
    if (!backingStore.removeProcess(processId))
        return false;

    // Release all physical frames owned by the process
    for (unsigned int i = 0;
         i < frameTable.size();
         i++) {

        MemoryFrame& frame = frameTable[i];

        if (!frame.occupied ||
            frame.processId != processId) {
            continue;
        }

        unsigned int startAddress = i * frameSize;

        // Clear the released physical memory
        std::fill(
            physicalMemory.begin() + startAddress,
            physicalMemory.begin() + startAddress + frameSize,
            0
        );

        // Reset physical frame information
        frame = MemoryFrame{};

        // Remove released frame from FIFO queue
        fifoQueue.erase(
            std::remove(
                fifoQueue.begin(),
                fifoQueue.end(),
                static_cast<int>(i)
            ),
            fifoQueue.end()
        );
    }

    // Remove process virtual memory and page table
    processTable.erase(it);

    return true;
}


ProcessMemoryStats MemoryManager::getProcessStats(
    int processId) const
{
    std::lock_guard<std::mutex> lock(memoryMutex);

    ProcessMemoryStats stats;

    auto it = processTable.find(processId);

    if (it == processTable.end())
        return stats;

    const ProcessMemory& processMemory = it->second;

    stats.exists = true;
    stats.virtualMemory = processMemory.memorySize;

    stats.totalPages = static_cast<unsigned int>(
        processMemory.pageTable.size()
    );

    // Count pages according to their current location
    for (const PageTableEntry& page :
         processMemory.pageTable) {

        if (page.present) {
            stats.residentPages++;
        }
        else if (page.inBackingStore) {
            stats.swappedPages++;
        }
        else {
            stats.untouchedPages++;
        }
    }

    // Actual occupied physical memory
    stats.physicalMemory =
        stats.residentPages * frameSize;

    return stats;
}