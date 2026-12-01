
#include "../source/memory.h"

#include <iostream>
#include <string>
#include <stdexcept>
#include <cstdio>
#include <vector>

using namespace std;

int passed = 0;
int failed = 0;

void expect(bool condition, const string& testName)
{
    if (condition) {
        cout << "[PASS] " << testName << endl;
        passed++;
    }
    else {
        cout << "[FAIL] " << testName << endl;
        failed++;
    }
}

int main()
{
    cout << "============================================" << endl;
    cout << "        NekOS Memory Manager Test Suite     " << endl;
    cout << "============================================" << endl;

    // ============================================
    // Physical Memory Initialization
    // ============================================

    cout << "\n--- Physical Memory Initialization ---" << endl;

    MemoryManager manager("test_memory.txt");

    expect(!manager.isInitialized(),
           "Memory is not initialized before startup");

    manager.initialize(16384, 256);

    expect(manager.isInitialized(),
           "Physical memory initialized successfully");

    MemoryStats stats = manager.getStats();

    expect(stats.totalMemory == 16384,
           "Correct total physical memory");

    expect(stats.frameSize == 256,
           "Correct frame size");

    expect(stats.totalFrames == 64,
           "Correct number of physical frames");

    expect(stats.usedFrames == 0,
           "No occupied frames after initialization");

    expect(stats.freeFrames == 64,
           "All physical frames are initially free");

    expect(stats.usedMemory == 0,
           "Initial used memory is zero");

    expect(stats.freeMemory == 16384,
           "All physical memory is initially available");

    expect(stats.pageFaults == 0 &&
           stats.pagesPagedIn == 0 &&
           stats.pagesPagedOut == 0,
           "Paging counters are initially zero");

    // ============================================
    // Memory Configuration Boundaries
    // ============================================

    cout << "\n--- Memory Configuration Boundaries ---" << endl;

    MemoryManager minimumManager("test_minimum.txt");

    minimumManager.initialize(64, 64);

    expect(minimumManager.getStats().totalFrames == 1,
           "Accept minimum memory configuration");

    MemoryManager maximumManager("test_maximum.txt");

    maximumManager.initialize(65536, 64);

    expect(maximumManager.getStats().totalFrames == 1024,
           "Accept maximum physical memory configuration");

    // ============================================
    // Invalid Memory Configurations
    // ============================================

    cout << "\n--- Invalid Memory Configurations ---" << endl;

    bool rejected = false;

    try {
        MemoryManager invalidManager("test_invalid.txt");
        invalidManager.initialize(1000, 64);
    }
    catch (const invalid_argument&) {
        rejected = true;
    }

    expect(rejected,
           "Reject non-power-of-two memory size");

    rejected = false;

    try {
        MemoryManager invalidManager("test_invalid.txt");
        invalidManager.initialize(64, 256);
    }
    catch (const invalid_argument&) {
        rejected = true;
    }

    expect(rejected,
           "Reject frame larger than physical memory");

    rejected = false;

    try {
        MemoryManager invalidManager("test_invalid.txt");
        invalidManager.initialize(16384, 0);
    }
    catch (const invalid_argument&) {
        rejected = true;
    }

    expect(rejected,
           "Reject zero frame size");

    rejected = false;

    try {
        manager.initialize(16384, 256);
    }
    catch (const logic_error&) {
        rejected = true;
    }

    expect(rejected,
           "Prevent repeated memory initialization");

    // ============================================
    // Virtual Memory and Page Tables
    // ============================================

    cout << "\n--- Virtual Memory and Page Tables ---" << endl;

    MemoryManager virtualMemory("test_virtual.txt");

    expect(!virtualMemory.registerProcess(1, 1024),
           "Reject process registration before initialization");

    virtualMemory.initialize(16384, 256);

    expect(virtualMemory.registerProcess(1, 1024),
           "Register process with 1024 bytes");

    expect(virtualMemory.hasProcess(1),
           "Registered process exists");

    expect(virtualMemory.getProcessMemorySize(1) == 1024,
           "Correct process virtual memory size");

    expect(virtualMemory.getProcessPageCount(1) == 4,
           "Correct number of virtual pages");

    expect(!virtualMemory.isPagePresent(1, 0),
           "First page is initially not present");

    bool allPagesAbsent = true;

    for (unsigned int i = 0; i < 4; i++) {
        if (virtualMemory.isPagePresent(1, i)) {
            allPagesAbsent = false;
        }
    }

    expect(allPagesAbsent,
           "All virtual pages are initially not present");

    expect(virtualMemory.getStats().usedFrames == 0,
           "Process registration does not occupy physical frames");

    expect(virtualMemory.getStats().freeMemory == 16384,
           "Physical memory remains free after registration");

    expect(!virtualMemory.registerProcess(1, 2048),
           "Reject duplicate process ID");

    expect(virtualMemory.registerProcess(2, 4096),
           "Register second process");

    expect(virtualMemory.getProcessPageCount(2) == 16,
           "Second process has correct page count");

    expect(virtualMemory.getProcessPageCount(1) == 4,
           "Processes maintain independent page tables");

    expect(!virtualMemory.registerProcess(3, 1000),
           "Reject invalid process memory size");

    expect(!virtualMemory.registerProcess(-1, 1024),
           "Reject negative process ID");

    expect(!virtualMemory.hasProcess(999),
           "Unknown process does not exist");

    expect(!virtualMemory.isPagePresent(1, 100),
           "Handle invalid page number safely");

    // Virtual memory may exceed physical memory

    expect(virtualMemory.registerProcess(3, 65536),
           "Accept virtual memory larger than physical memory");

    expect(virtualMemory.getProcessPageCount(3) == 256,
           "Correct page count for large virtual memory");

    // Process memory may be smaller than one frame

    expect(virtualMemory.registerProcess(4, 64),
           "Accept process memory smaller than frame size");

    expect(virtualMemory.getProcessPageCount(4) == 1,
           "Small process requires one virtual page");

    expect(virtualMemory.getStats().pageFaults == 0,
           "Process registration does not trigger page faults");

    // ============================================
    // Address Translation and Demand Paging
    // ============================================

    cout << "\n--- Address Translation and Demand Paging ---"
         << endl;

    MemoryManager pagingManager("test_paging.txt");

    expect(
        pagingManager.translateAddress(1, 0).status ==
            MemoryAccessStatus::NOT_INITIALIZED,
        "Reject address translation before initialization"
    );

    pagingManager.initialize(16384, 256);

    expect(
        pagingManager.registerProcess(1, 1024),
        "Register process for demand paging"
    );

    expect(
        pagingManager.translateAddress(999, 0).status ==
            MemoryAccessStatus::PROCESS_NOT_FOUND,
        "Reject address translation for unknown process"
    );

    expect(
        pagingManager.translateAddress(1, 1024).status ==
            MemoryAccessStatus::INVALID_ADDRESS,
        "Reject address outside process virtual memory"
    );

    AddressTranslation translation =
        pagingManager.translateAddress(1, 300);

    expect(
        translation.status == MemoryAccessStatus::PAGE_FAULT,
        "Detect page fault for absent page"
    );

    expect(
        translation.pageNumber == 1,
        "Calculate correct virtual page number"
    );

    expect(
        translation.offset == 44,
        "Calculate correct page offset"
    );

    expect(
        pagingManager.getStats().usedFrames == 0,
        "Address translation alone does not allocate frames"
    );

    expect(
        pagingManager.handlePageFault(1, 300) ==
            MemoryAccessStatus::SUCCESS,
        "Handle page fault successfully"
    );

    expect(
        pagingManager.isPagePresent(1, 1),
        "Requested page is now present"
    );

    expect(
        !pagingManager.isPagePresent(1, 0),
        "Unrequested page remains absent"
    );

    translation = pagingManager.translateAddress(1, 300);

    expect(
        translation.status == MemoryAccessStatus::SUCCESS,
        "Translate address successfully after page fault"
    );

    expect(
        translation.frameNumber == 0,
        "First loaded page occupies frame zero"
    );

    expect(
        translation.physicalAddress == 44,
        "Calculate correct physical address"
    );

    expect(
        pagingManager.getStats().usedFrames == 1,
        "One physical frame is occupied"
    );

    expect(
        pagingManager.getStats().usedMemory == 256,
        "Correct used physical memory after page fault"
    );

    expect(
        pagingManager.getStats().freeMemory == 16128,
        "Correct free physical memory after page fault"
    );

    expect(
        pagingManager.getStats().pageFaults == 1,
        "Page fault counter increments correctly"
    );

    expect(
        pagingManager.getStats().pagesPagedIn == 1,
        "Page-in counter increments correctly"
    );

    expect(
        pagingManager.getStats().pagesPagedOut == 0,
        "No pages evicted when free frames are available"
    );

    expect(
        pagingManager.handlePageFault(1, 300) ==
            MemoryAccessStatus::SUCCESS,
        "Handle already loaded page safely"
    );

    expect(
        pagingManager.getStats().pageFaults == 1,
        "Already loaded page does not cause another fault"
    );

    expect(
        pagingManager.handlePageFault(1, 600) ==
            MemoryAccessStatus::SUCCESS,
        "Load another virtual page on demand"
    );

    translation = pagingManager.translateAddress(1, 600);

    expect(
        translation.frameNumber == 1,
        "Second loaded page occupies next available frame"
    );

    expect(
        translation.physicalAddress == 344,
        "Correct physical address for second loaded page"
    );

    expect(
        pagingManager.getStats().usedFrames == 2,
        "Two physical frames are occupied"
    );

    // ============================================
    // Process Memory Isolation
    // ============================================

    cout << "\n--- Process Memory Isolation ---" << endl;

    expect(
        pagingManager.registerProcess(2, 1024),
        "Register second process for demand paging"
    );

    expect(
        !pagingManager.isPagePresent(2, 1),
        "Second process has independent page presence"
    );

    expect(
        pagingManager.handlePageFault(2, 300) ==
            MemoryAccessStatus::SUCCESS,
        "Load page belonging to second process"
    );

    AddressTranslation secondTranslation =
        pagingManager.translateAddress(2, 300);

    expect(
        secondTranslation.frameNumber == 2,
        "Second process receives separate physical frame"
    );

    expect(
        secondTranslation.physicalAddress !=
            pagingManager.translateAddress(1, 300)
                .physicalAddress,
        "Same virtual address maps to different physical memory"
    );

    // ============================================
    // FIFO Page Replacement and Backing Store
    // ============================================

    cout << "\n--- FIFO Page Replacement and Backing Store ---"
         << endl;

    MemoryManager smallPagingManager("test_fifo.txt");

    smallPagingManager.initialize(128, 64);

    BackingStore testStore("test_fifo.txt");

    expect(
        smallPagingManager.registerProcess(1, 256),
        "Register process larger than physical memory"
    );

    expect(
        smallPagingManager.handlePageFault(1, 0) ==
            MemoryAccessStatus::SUCCESS,
        "Load first page into limited physical memory"
    );

    expect(
        smallPagingManager.handlePageFault(1, 64) ==
            MemoryAccessStatus::SUCCESS,
        "Load second page into limited physical memory"
    );

    expect(
        smallPagingManager.getStats().freeFrames == 0,
        "Physical memory is now full"
    );

    expect(
        smallPagingManager.handlePageFault(1, 128) ==
            MemoryAccessStatus::SUCCESS,
        "Allocate page even when physical memory is full"
    );

    expect(
        !smallPagingManager.isPagePresent(1, 0),
        "FIFO evicts oldest loaded page"
    );

    expect(
        smallPagingManager.isPagePresent(1, 1),
        "Second loaded page remains present"
    );

    expect(
        smallPagingManager.isPagePresent(1, 2),
        "Requested page is successfully loaded"
    );

    expect(
        testStore.hasPage(1, 0),
        "Evicted page exists in backing store"
    );

    expect(
        testStore.getStoredPageCount() == 1,
        "One evicted page is stored on disk"
    );

    vector<uint8_t> storedData;

    expect(
        testStore.loadPage(1, 0, storedData),
        "Read evicted page from backing store"
    );

    expect(
        storedData == vector<uint8_t>(64, 0),
        "Evicted page preserves its original bytes"
    );

    expect(
        smallPagingManager.getStats().usedFrames == 2,
        "Page replacement preserves occupied frame count"
    );

    expect(
        smallPagingManager.getStats().pagesPagedOut == 1,
        "Page-out counter increments after eviction"
    );

    expect(
        smallPagingManager.getStats().pagesPagedIn == 3,
        "Page-in counter includes replacement page"
    );

    expect(
        smallPagingManager.getStats().pageFaults == 3,
        "Correct page fault count after replacement"
    );

    AddressTranslation fifoTranslation =
        smallPagingManager.translateAddress(1, 128);

    expect(
        fifoTranslation.frameNumber == 0,
        "Requested page reuses evicted physical frame"
    );

    // ============================================
    // Restore Evicted Pages
    // ============================================

    cout << "\n--- Restore Evicted Pages ---" << endl;

    expect(
        smallPagingManager.translateAddress(1, 0).status ==
            MemoryAccessStatus::PAGE_FAULT,
        "Accessing evicted page triggers page fault"
    );

    expect(
        smallPagingManager.handlePageFault(1, 0) ==
            MemoryAccessStatus::SUCCESS,
        "Restore evicted page successfully"
    );

    expect(
        smallPagingManager.isPagePresent(1, 0),
        "Restored page is present in physical memory"
    );

    expect(
        !smallPagingManager.isPagePresent(1, 1),
        "FIFO evicts next oldest page"
    );

    expect(
        smallPagingManager.isPagePresent(1, 2),
        "Newer page remains present"
    );

    expect(
        !testStore.hasPage(1, 0),
        "Restored page is removed from backing store"
    );

    expect(
        testStore.hasPage(1, 1),
        "Newly evicted page is saved to backing store"
    );

    expect(
        testStore.getStoredPageCount() == 1,
        "Backing store contains correct number of pages"
    );

    expect(
        smallPagingManager.getStats().pagesPagedOut == 2,
        "Correct accumulated page-out count"
    );

    expect(
        smallPagingManager.getStats().pagesPagedIn == 4,
        "Correct accumulated page-in count"
    );

    expect(
        smallPagingManager.getStats().pageFaults == 4,
        "Correct accumulated page fault count"
    );

    fifoTranslation =
        smallPagingManager.translateAddress(1, 0);

    expect(
        fifoTranslation.status ==
            MemoryAccessStatus::SUCCESS &&
        fifoTranslation.frameNumber == 1,
        "Restored page occupies correct physical frame"
    );

    // ============================================
    // Cross-Process Page Replacement
    // ============================================

    cout << "\n--- Cross-Process Page Replacement ---"
         << endl;

    expect(
        smallPagingManager.registerProcess(2, 128),
        "Register another process with full physical memory"
    );

    expect(
        smallPagingManager.handlePageFault(2, 0) ==
            MemoryAccessStatus::SUCCESS,
        "Allocate page for another process using FIFO"
    );

    expect(
        !smallPagingManager.isPagePresent(1, 2),
        "FIFO can evict a page belonging to another process"
    );

    expect(
        smallPagingManager.isPagePresent(2, 0),
        "Second process page is successfully loaded"
    );

    expect(
        testStore.hasPage(1, 2),
        "Evicted page retains correct process ownership"
    );

    expect(
        !testStore.hasPage(2, 0),
        "Resident page is not stored on disk"
    );

    expect(
        smallPagingManager.getStats().usedFrames == 2,
        "Cross-process eviction preserves frame count"
    );

    expect(
        smallPagingManager.getStats().pagesPagedOut == 3,
        "Correct page-out count after cross-process eviction"
    );

    
    // ============================================
    // READ and WRITE Memory Operations
    // ============================================

    cout << "\n--- READ and WRITE Memory Operations ---"
        << endl;

    MemoryManager rwManager("test_rw.txt");

    uint16_t value = 0;

    expect(
        rwManager.readMemory(1, 0, value) ==
            MemoryAccessStatus::NOT_INITIALIZED,
        "Reject READ before initialization"
    );

    expect(
        rwManager.writeMemory(1, 0, 100) ==
            MemoryAccessStatus::NOT_INITIALIZED,
        "Reject WRITE before initialization"
    );

    rwManager.initialize(256, 64);

    expect(
        rwManager.registerProcess(1, 256),
        "Register process for READ and WRITE"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS,
        "READ uninitialized memory successfully"
    );

    expect(
        value == 0,
        "Uninitialized memory returns zero"
    );

    expect(
        rwManager.writeMemory(1, 100, 12345) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE 16-bit value successfully"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 12345,
        "READ retrieves previously written value"
    );

    expect(
        rwManager.writeMemory(1, 100, 65535) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE maximum unsigned 16-bit value"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 65535,
        "READ preserves maximum unsigned value"
    );

    expect(
        rwManager.writeMemory(1, 100, 0) ==
            MemoryAccessStatus::SUCCESS,
        "Overwrite existing value with zero"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 0,
        "READ retrieves overwritten value"
    );

    expect(
        rwManager.writeMemory(1, 102, 4321) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE to another virtual address"
    );

    expect(
        rwManager.readMemory(1, 102, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 4321,
        "READ retrieves independent memory value"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 0,
        "Adjacent memory value remains unchanged"
    );

    // ============================================
    // Memory Access Validation
    // ============================================

    cout << "\n--- Memory Access Validation ---" << endl;

    expect(
        rwManager.readMemory(999, 0, value) ==
            MemoryAccessStatus::PROCESS_NOT_FOUND,
        "Reject READ from unknown process"
    );

    expect(
        rwManager.writeMemory(999, 0, 100) ==
            MemoryAccessStatus::PROCESS_NOT_FOUND,
        "Reject WRITE from unknown process"
    );

    expect(
        rwManager.readMemory(1, 256, value) ==
            MemoryAccessStatus::INVALID_ADDRESS,
        "Reject READ outside virtual memory"
    );

    expect(
        rwManager.writeMemory(1, 256, 100) ==
            MemoryAccessStatus::INVALID_ADDRESS,
        "Reject WRITE outside virtual memory"
    );

    expect(
        rwManager.readMemory(1, 255, value) ==
            MemoryAccessStatus::INVALID_ADDRESS,
        "Reject READ extending beyond memory boundary"
    );

    expect(
        rwManager.writeMemory(1, 255, 100) ==
            MemoryAccessStatus::INVALID_ADDRESS,
        "Reject WRITE extending beyond memory boundary"
    );

    expect(
        rwManager.writeMemory(1, 254, 500) ==
            MemoryAccessStatus::SUCCESS,
        "Allow WRITE at last valid two-byte address"
    );

    expect(
        rwManager.readMemory(1, 254, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 500,
        "Allow READ at last valid two-byte address"
    );

    expect(
        rwManager.writeMemory(1, 255, 65535) ==
            MemoryAccessStatus::INVALID_ADDRESS &&
        rwManager.readMemory(1, 254, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 500,
        "Invalid WRITE does not modify valid memory"
    );

    // ============================================
    // Cross-Page Memory Access
    // ============================================

    cout << "\n--- Cross-Page Memory Access ---" << endl;

    expect(
        rwManager.writeMemory(1, 63, 4660) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE value spanning two virtual pages"
    );

    expect(
        rwManager.isPagePresent(1, 0) &&
        rwManager.isPagePresent(1, 1),
        "Both required virtual pages are loaded"
    );

    expect(
        rwManager.readMemory(1, 63, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 4660,
        "READ reconstructs value spanning two pages"
    );

    // ============================================
    // READ and WRITE Process Isolation
    // ============================================

    cout << "\n--- READ and WRITE Process Isolation ---"
        << endl;

    expect(
        rwManager.registerProcess(2, 256),
        "Register second process for memory access"
    );

    expect(
        rwManager.writeMemory(1, 100, 1111) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE value belonging to first process"
    );

    expect(
        rwManager.writeMemory(2, 100, 2222) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE different value at same virtual address"
    );

    expect(
        rwManager.readMemory(1, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 1111,
        "First process retains its own value"
    );

    expect(
        rwManager.readMemory(2, 100, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 2222,
        "Second process retains its own value"
    );

    // ============================================
    // Data Preservation After Page Eviction
    // ============================================

    cout << "\n--- Data Preservation After Page Eviction ---"
        << endl;

    MemoryManager evictionManager("test_eviction.txt");

    evictionManager.initialize(128, 64);

    expect(
        evictionManager.registerProcess(1, 256),
        "Register process for eviction data testing"
    );

    expect(
        evictionManager.writeMemory(1, 10, 54321) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE nonzero value into first page"
    );

    expect(
        evictionManager.writeMemory(1, 70, 12345) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE nonzero value into second page"
    );

    expect(
        evictionManager.writeMemory(1, 130, 9999) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE third page triggers FIFO eviction"
    );

    expect(
        !evictionManager.isPagePresent(1, 0),
        "First page is evicted after memory becomes full"
    );

    BackingStore evictionStore("test_eviction.txt");

    vector<uint8_t> evictedBytes;

    expect(
        evictionStore.loadPage(1, 0, evictedBytes),
        "Evicted nonzero page is saved to disk"
    );

    expect(
        evictedBytes.size() == 64 &&
        evictedBytes[10] == 0x31 &&
        evictedBytes[11] == 0xD4,
        "Backing store preserves actual written bytes"
    );

    expect(
        evictionManager.readMemory(1, 10, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 54321,
        "READ restores original value after eviction"
    );

    expect(
        evictionManager.readMemory(1, 70, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 12345,
        "Second evicted page retains original value"
    );

    expect(
        evictionManager.readMemory(1, 130, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 9999,
        "Third page retains value after replacements"
    );

    // ============================================
    // Cross-Page Access with One Physical Frame
    // ============================================

    cout << "\n--- Single-Frame Cross-Page Access ---"
        << endl;

    MemoryManager singleFrameManager(
        "test_singleframe.txt"
    );

    singleFrameManager.initialize(64, 64);

    expect(
        singleFrameManager.registerProcess(1, 128),
        "Register process with only one physical frame"
    );

    expect(
        singleFrameManager.writeMemory(1, 63, 65535) ==
            MemoryAccessStatus::SUCCESS,
        "WRITE across pages using one physical frame"
    );

    expect(
        singleFrameManager.readMemory(1, 63, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 65535,
        "READ across pages using one physical frame"
    );

    expect(
        singleFrameManager.getStats().usedFrames == 1,
        "Single-frame access preserves physical capacity"
    );

    expect(
        singleFrameManager.getStats().pagesPagedOut > 0,
        "Single-frame cross-page access triggers eviction"
    );


    // ============================================
    // Process Memory Deallocation
    // ============================================

    cout << "\n--- Process Memory Deallocation ---"
         << endl;

    MemoryManager releaseManager("test_release.txt");

    expect(
        !releaseManager.releaseProcess(1),
        "Reject process release before initialization"
    );

    releaseManager.initialize(128, 64);

    expect(
        !releaseManager.releaseProcess(999),
        "Reject release of unknown process"
    );

    expect(
        releaseManager.registerProcess(1, 256),
        "Register first process for deallocation"
    );

    expect(
        releaseManager.registerProcess(2, 256),
        "Register second process for deallocation"
    );

    expect(
        releaseManager.writeMemory(1, 0, 1111) ==
            MemoryAccessStatus::SUCCESS,
        "Allocate first page of first process"
    );

    expect(
        releaseManager.writeMemory(2, 0, 2222) ==
            MemoryAccessStatus::SUCCESS,
        "Allocate first page of second process"
    );

    expect(
        releaseManager.writeMemory(1, 64, 3333) ==
            MemoryAccessStatus::SUCCESS,
        "Allocate another page and trigger eviction"
    );

    BackingStore releaseStore("test_release.txt");

    expect(
        releaseStore.hasPage(1, 0),
        "First process has a page in backing store"
    );

    expect(
        releaseManager.getStats().usedFrames == 2,
        "Physical memory is full before deallocation"
    );

    MemoryStats beforeRelease =
        releaseManager.getStats();

    expect(
        releaseManager.releaseProcess(1),
        "Release first process successfully"
    );

    expect(
        !releaseManager.hasProcess(1),
        "Released process is removed from process table"
    );

    expect(
        releaseManager.getProcessPageCount(1) == 0,
        "Released process page table is removed"
    );

    expect(
        releaseManager.getProcessMemorySize(1) == 0,
        "Released process virtual memory is removed"
    );

    expect(
        !releaseStore.hasPage(1, 0),
        "Released process pages are removed from disk"
    );

    expect(
        releaseManager.getStats().usedFrames == 1,
        "Released physical frame becomes available"
    );

    expect(
        releaseManager.getStats().freeFrames == 1,
        "Correct free frame count after deallocation"
    );

    expect(
        releaseManager.getStats().usedMemory == 64,
        "Correct used memory after deallocation"
    );

    expect(
        releaseManager.getStats().freeMemory == 64,
        "Correct free memory after deallocation"
    );

    expect(
        releaseManager.hasProcess(2),
        "Other process remains registered"
    );

    expect(
        releaseManager.readMemory(2, 0, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 2222,
        "Other process retains original memory value"
    );

    expect(
        releaseManager.readMemory(1, 0, value) ==
            MemoryAccessStatus::PROCESS_NOT_FOUND,
        "Released process cannot access memory"
    );

    expect(
        !releaseManager.releaseProcess(1),
        "Reject repeated release of same process"
    );

    MemoryStats afterRelease =
        releaseManager.getStats();

    expect(
        afterRelease.pageFaults ==
            beforeRelease.pageFaults &&
        afterRelease.pagesPagedIn ==
            beforeRelease.pagesPagedIn &&
        afterRelease.pagesPagedOut ==
            beforeRelease.pagesPagedOut,
        "Deallocation preserves accumulated paging counters"
    );

    // ============================================
    // Reuse Released Memory
    // ============================================

    cout << "\n--- Reuse Released Memory ---"
         << endl;

    expect(
        releaseManager.registerProcess(3, 256),
        "Register new process after deallocation"
    );

    expect(
        releaseManager.readMemory(3, 0, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 0,
        "Reused physical frame contains zeroed memory"
    );

    expect(
        releaseManager.getStats().usedFrames == 2,
        "Released physical frame is successfully reused"
    );

    expect(
        releaseManager.getStats().pagesPagedOut ==
            beforeRelease.pagesPagedOut,
        "Reusing free frame does not trigger eviction"
    );

    expect(
        releaseManager.writeMemory(3, 64, 4444) ==
            MemoryAccessStatus::SUCCESS,
        "Load additional page after frame reuse"
    );

    expect(
        !releaseManager.isPagePresent(2, 0),
        "FIFO correctly evicts oldest remaining page"
    );

    expect(
        releaseStore.hasPage(2, 0),
        "Evicted page retains correct process ownership"
    );

    expect(
        releaseManager.isPagePresent(3, 0),
        "Newer page remains present after eviction"
    );

    // ============================================
    // Complete Memory Cleanup
    // ============================================

    cout << "\n--- Complete Memory Cleanup ---"
         << endl;

    expect(
        releaseManager.releaseProcess(2),
        "Release process with only swapped-out pages"
    );

    expect(
        !releaseStore.hasPage(2, 0),
        "Remove swapped-out pages of released process"
    );

    expect(
        releaseManager.releaseProcess(3),
        "Release final active process"
    );

    expect(
        releaseManager.getStats().usedFrames == 0,
        "All physical frames are released"
    );

    expect(
        releaseManager.getStats().freeFrames == 2,
        "All physical frames are available again"
    );

    expect(
        releaseManager.getStats().usedMemory == 0,
        "Used memory returns to zero"
    );

    expect(
        releaseManager.getStats().freeMemory == 128,
        "All physical memory becomes available"
    );

    expect(
        releaseStore.getStoredPageCount() == 0,
        "Backing store is empty after all processes terminate"
    );

    expect(
        releaseManager.registerProcess(1, 256),
        "Previously released process ID can be reused"
    );

    expect(
        releaseManager.readMemory(1, 0, value) ==
            MemoryAccessStatus::SUCCESS &&
        value == 0,
        "Reused process ID has no previous memory data"
    );

    expect(
        releaseManager.releaseProcess(1),
        "Release reused process successfully"
    );

    // ============================================
    // Release Process Without Allocated Pages
    // ============================================

    cout << "\n--- Release Unallocated Process ---"
         << endl;

    expect(
        releaseManager.registerProcess(4, 256),
        "Register process without accessing memory"
    );

    expect(
        releaseManager.releaseProcess(4),
        "Release process without allocated physical frames"
    );

    expect(
        releaseManager.getStats().usedFrames == 0,
        "Releasing unallocated process preserves free memory"
    );


    // ============================================
    // Individual Process Memory Statistics
    // ============================================

    cout << "\n--- Process Memory Statistics ---"
         << endl;

    MemoryManager statsManager("test_stats.txt");

    expect(
        !statsManager.getProcessStats(1).exists,
        "Process statistics unavailable before initialization"
    );

    statsManager.initialize(128, 64);

    expect(
        !statsManager.getProcessStats(999).exists,
        "Unknown process has no memory statistics"
    );

    expect(
        statsManager.registerProcess(1, 256),
        "Register process for statistics testing"
    );

    ProcessMemoryStats ps =
        statsManager.getProcessStats(1);

    expect(
        ps.exists,
        "Registered process has memory statistics"
    );

    expect(
        ps.virtualMemory == 256,
        "Correct process virtual memory size"
    );

    expect(
        ps.totalPages == 4,
        "Correct total virtual page count"
    );

    expect(
        ps.physicalMemory == 0,
        "Initial physical memory usage is zero"
    );

    expect(
        ps.residentPages == 0,
        "Initially no resident pages"
    );

    expect(
        ps.swappedPages == 0,
        "Initially no swapped pages"
    );

    expect(
        ps.untouchedPages == 4,
        "Initially all pages are untouched"
    );

    expect(
        statsManager.writeMemory(1, 0, 1111) ==
            MemoryAccessStatus::SUCCESS,
        "Access first page for statistics testing"
    );

    ps = statsManager.getProcessStats(1);

    expect(
        ps.residentPages == 1,
        "Resident page count increases after access"
    );

    expect(
        ps.physicalMemory == 64,
        "Physical usage reflects occupied frame size"
    );

    expect(
        ps.untouchedPages == 3,
        "Untouched page count decreases after access"
    );

    expect(
        statsManager.writeMemory(1, 64, 2222) ==
            MemoryAccessStatus::SUCCESS,
        "Access second page"
    );

    expect(
        statsManager.writeMemory(1, 128, 3333) ==
            MemoryAccessStatus::SUCCESS,
        "Access third page and trigger eviction"
    );

    ps = statsManager.getProcessStats(1);

    expect(
        ps.residentPages == 2,
        "Correct resident page count after eviction"
    );

    expect(
        ps.swappedPages == 1,
        "Correct swapped page count after eviction"
    );

    expect(
        ps.untouchedPages == 1,
        "Correct untouched page count after eviction"
    );

    expect(
        ps.physicalMemory == 128,
        "Correct physical memory usage after eviction"
    );

    expect(
        ps.residentPages +
        ps.swappedPages +
        ps.untouchedPages == ps.totalPages,
        "Page statistics account for every virtual page"
    );

    // ============================================
    // Cross-Process Memory Statistics
    // ============================================

    cout << "\n--- Cross-Process Memory Statistics ---"
         << endl;

    expect(
        statsManager.registerProcess(2, 128),
        "Register second process for statistics testing"
    );

    expect(
        statsManager.writeMemory(2, 0, 4444) ==
            MemoryAccessStatus::SUCCESS,
        "Second process loads a page"
    );

    ProcessMemoryStats ps1 =
        statsManager.getProcessStats(1);

    ProcessMemoryStats ps2 =
        statsManager.getProcessStats(2);

    expect(
        ps1.residentPages == 1,
        "First process loses one resident page"
    );

    expect(
        ps1.swappedPages == 2,
        "First process gains another swapped page"
    );

    expect(
        ps2.residentPages == 1,
        "Second process has one resident page"
    );

    expect(
        ps2.physicalMemory == 64,
        "Second process has correct physical usage"
    );

    expect(
        ps2.untouchedPages == 1,
        "Second process retains one untouched page"
    );

    expect(
        ps1.physicalMemory + ps2.physicalMemory ==
            statsManager.getStats().usedMemory,
        "Per-process usage matches system memory usage"
    );

    // ============================================
    // Statistics After Process Release
    // ============================================

    cout << "\n--- Statistics After Process Release ---"
         << endl;

    expect(
        statsManager.releaseProcess(1),
        "Release first process for statistics testing"
    );

    expect(
        !statsManager.getProcessStats(1).exists,
        "Released process has no memory statistics"
    );

    ps2 = statsManager.getProcessStats(2);

    expect(
        ps2.exists && ps2.physicalMemory == 64,
        "Other process statistics remain unchanged"
    );

    expect(
        statsManager.getStats().usedMemory == 64,
        "System statistics reflect released memory"
    );

    expect(
        statsManager.releaseProcess(2),
        "Release remaining process"
    );

    expect(
        statsManager.getStats().usedMemory == 0,
        "System memory usage returns to zero"
    );

    // ============================================
    // Clean Up Temporary Backing Store Files
    // ============================================

    std::remove("test_memory.txt");
    std::remove("test_minimum.txt");
    std::remove("test_maximum.txt");
    std::remove("test_invalid.txt");
    std::remove("test_virtual.txt");
    std::remove("test_paging.txt");
    std::remove("test_fifo.txt");
    std::remove("test_rw.txt");
    std::remove("test_eviction.txt");
    std::remove("test_singleframe.txt");
    std::remove("test_release.txt");
    std::remove("test_stats.txt");

    // ============================================
    // Test Results
    // ============================================

    cout << "\n============================================" << endl;

    cout << "RESULT: " << passed << "/"
         << passed + failed << " tests passed" << endl;

    if (failed == 0) {
        cout << "All memory tests passed!" << endl;
    }
    else {
        cout << failed << " test(s) failed." << endl;
    }

    cout << "============================================" << endl;

    return failed == 0 ? 0 : 1;
}
