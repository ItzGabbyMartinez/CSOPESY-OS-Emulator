
#include "../source/backingstore.h"

#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <cstdio>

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
    cout << "        NekOS Backing Store Test Suite      " << endl;
    cout << "============================================" << endl;

    const string TEST_FILE = "test_backingstore.txt";

    BackingStore store(TEST_FILE);

    // ============================================
    // Backing Store Initialization
    // ============================================

    cout << "\n--- Backing Store Initialization ---" << endl;

    expect(store.initialize(),
           "Initialize backing store successfully");

    ifstream file(TEST_FILE);

    expect(file.is_open(),
           "Backing store text file exists");

    file.close();

    expect(store.getStoredPageCount() == 0,
           "Backing store is initially empty");

    // ============================================
    // Saving and Loading Pages
    // ============================================

    cout << "\n--- Saving and Loading Pages ---" << endl;

    vector<uint8_t> pageData(64, 0);

    pageData[0] = 10;
    pageData[1] = 20;
    pageData[2] = 255;
    pageData[63] = 128;

    expect(store.savePage(1, 0, pageData),
           "Save page to backing store");

    expect(store.hasPage(1, 0),
           "Saved page exists in backing store");

    expect(store.getStoredPageCount() == 1,
           "Correct stored page count");

    vector<uint8_t> loadedData;

    expect(store.loadPage(1, 0, loadedData),
           "Load saved page successfully");

    expect(loadedData == pageData,
           "Loaded page preserves all original bytes");

    expect(loadedData.size() == 64,
           "Loaded page has correct size");

    // Verify persistence using another instance

    BackingStore reopenedStore(TEST_FILE);

    vector<uint8_t> reopenedData;

    expect(reopenedStore.loadPage(1, 0, reopenedData),
           "Read saved page from another instance");

    expect(reopenedData == pageData,
           "Page contents persist on disk");

    // ============================================
    // Process and Page Isolation
    // ============================================

    cout << "\n--- Process and Page Isolation ---" << endl;

    vector<uint8_t> secondPage(64, 100);

    expect(store.savePage(1, 1, secondPage),
           "Save another page of the same process");

    vector<uint8_t> thirdPage(64, 200);

    expect(store.savePage(2, 0, thirdPage),
           "Save page belonging to another process");

    expect(store.getStoredPageCount() == 3,
           "Three independent pages are stored");

    loadedData.clear();

    expect(store.loadPage(1, 1, loadedData) &&
           loadedData == secondPage,
           "Pages of the same process remain independent");

    loadedData.clear();

    expect(store.loadPage(2, 0, loadedData) &&
           loadedData == thirdPage,
           "Different processes maintain separate data");

    // ============================================
    // Updating Stored Pages
    // ============================================

    cout << "\n--- Updating Stored Pages ---" << endl;

    vector<uint8_t> updatedPage(64, 55);

    expect(store.savePage(1, 0, updatedPage),
           "Update existing stored page");

    expect(store.getStoredPageCount() == 3,
           "Updating a page does not create duplicates");

    loadedData.clear();

    expect(store.loadPage(1, 0, loadedData) &&
           loadedData == updatedPage,
           "Updated page contains latest data");

    // ============================================
    // Invalid Backing Store Operations
    // ============================================

    cout << "\n--- Invalid Backing Store Operations ---" << endl;

    expect(!store.hasPage(999, 0),
           "Unknown process page does not exist");

    expect(!store.loadPage(1, 999, loadedData),
           "Reject loading nonexistent page");

    expect(!store.savePage(-1, 0, pageData),
           "Reject negative process ID");

    expect(!store.savePage(1, 2, {}),
           "Reject empty page data");

    expect(!store.removePage(999, 0),
           "Reject removing nonexistent page");

    // ============================================
    // Removing Stored Pages
    // ============================================

    cout << "\n--- Removing Stored Pages ---" << endl;

    expect(store.removePage(1, 1),
           "Remove specific stored page");

    expect(!store.hasPage(1, 1),
           "Removed page no longer exists");

    expect(store.getStoredPageCount() == 2,
           "Page count decreases after removal");

    expect(store.removeProcess(1),
           "Remove all pages of a process");

    expect(!store.hasPage(1, 0),
           "Terminated process page is removed");

    expect(store.hasPage(2, 0),
           "Other process pages remain unaffected");

    expect(store.getStoredPageCount() == 1,
           "Correct page count after process removal");

    // ============================================
    // Backing Store Reset
    // ============================================

    cout << "\n--- Backing Store Reset ---" << endl;

    expect(store.initialize(),
           "Reset backing store successfully");

    expect(store.getStoredPageCount() == 0,
           "Backing store is empty after reset");

    // Remove temporary test file

    std::remove(TEST_FILE.c_str());

    // ============================================
    // Test Results
    // ============================================

    cout << "\n============================================" << endl;

    cout << "RESULT: " << passed << "/"
         << passed + failed << " tests passed" << endl;

    if (failed == 0) {
        cout << "All backing store tests passed!" << endl;
    }
    else {
        cout << failed << " test(s) failed." << endl;
    }

    cout << "============================================" << endl;

    return failed == 0 ? 0 : 1;
}
