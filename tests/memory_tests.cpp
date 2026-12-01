#include "../source/memory.h"

#include <iostream>
#include <string>
#include <stdexcept>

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

    cout << "\n--- Physical Memory Initialization ---" << endl;

    MemoryManager manager;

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

    cout << "\n--- Memory Configuration Boundaries ---" << endl;

    MemoryManager minimumManager;
    minimumManager.initialize(64, 64);

    expect(minimumManager.getStats().totalFrames == 1,
           "Accept minimum memory configuration");

    MemoryManager maximumManager;
    maximumManager.initialize(65536, 64);

    expect(maximumManager.getStats().totalFrames == 1024,
           "Accept maximum physical memory configuration");

    cout << "\n--- Invalid Memory Configurations ---" << endl;

    bool rejected = false;

    try {
        MemoryManager invalidManager;
        invalidManager.initialize(1000, 64);
    }
    catch (const invalid_argument&) {
        rejected = true;
    }

    expect(rejected,
           "Reject non-power-of-two memory size");

    rejected = false;

    try {
        MemoryManager invalidManager;
        invalidManager.initialize(64, 256);
    }
    catch (const invalid_argument&) {
        rejected = true;
    }

    expect(rejected,
           "Reject frame larger than physical memory");

    rejected = false;

    try {
        MemoryManager invalidManager;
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