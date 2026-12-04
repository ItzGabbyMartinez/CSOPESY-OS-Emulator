#include "report.h"
#include "scheduler.h"
#include "process.h"
#include "config.h"
#include "memory.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <mutex>
#include <string>
#include <vector>
#include <utility>
#include <cstdint>

using namespace std;

extern mutex inputMutex;    // console lock, defined in cli.cpp

// ============================================================
// HELPERS
// ============================================================

// Tells us if a process is "active". A process stays active until it finishes.
static bool isActiveState(const string& state) {
    return state == "Running" || state == "Waiting" || state == "Sleeping";   // anything not finished
}

struct ProcessSummary {
    int usedCores = 0;
    int activeProcesses = 0;            // how many processes are Running / Waiting / Sleeping
    int inactiveProcesses = 0;          // how many processes are Finished
    vector<pair<string, int>> onCore; 
};

// Goes through the process list once and fills in a ProcessSummary
static ProcessSummary summarizeProcesses() {
    ProcessSummary summary;

    lock(processMutex, processListMutex);
    lock_guard<mutex> dataLock(processMutex, adopt_lock);
    lock_guard<mutex> listLock(processListMutex, adopt_lock);

    for (const Process& p : allProcesses) {
        if (!p.memoryViolation && isActiveState(p.state)) summary.activeProcesses++;          // still alive, count it as active
        else if (!p.memoryViolation && p.state == "Finished") summary.inactiveProcesses++;    // done, count it as inactive

        // coreId stays set while a process sleeps, counts sleeping processes on a core
        if (p.coreId >= 0 && p.state != "Finished") {                   // the process is sitting on a core
            summary.usedCores++;                                        // core is being used
            summary.onCore.push_back(make_pair(p.name, p.id));          // remember who it is for the list
        }
    }
    return summary;
}

// Prints one vmstat line: the number on the right side, then its label
static void vmstatLine(ostringstream& out, uint64_t value, const string& label) {
    out << right << setw(12) << value << " " << label << "\n"; 
}

// ============================================================
// PROCESS-SMI (main menu)
// ============================================================
void printMainProcessSmi() {
    MemoryStats mem = memoryManager.getStats();         // ask the memory manager for the memory numbers
    ProcessSummary summary = summarizeProcesses();      // collect the process numbers

    int totalCores = systemConfig.numCpu;               // how many cores from config.txt
    int cpuUtil = (totalCores > 0)
        ? (summary.usedCores * 100) / totalCores        // percent of cores that are busy
        : 0;
    int memUtil = (mem.totalMemory > 0)
        ? (int)(((uint64_t)mem.usedMemory * 100) / mem.totalMemory)     // percent of memory that is used
        : 0;                                            // no memory means 0%

    ostringstream out;
    out << "---------------------------------------------\n";
    out << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n";
    out << "---------------------------------------------\n";
    out << "CPU-Util: " << cpuUtil << "%\n";
    out << "Memory Usage: " << mem.usedMemory << "B / " << mem.totalMemory << "B\n";
    out << "Memory Util: " << memUtil << "%\n";
    out << "\n";
    out << "---------------------------------------------\n";
    out << "Running processes and memory usage:\n";
    out << "---------------------------------------------\n";

    for (const auto& proc : summary.onCore) {           // go through each process that is on a core
        
        ProcessMemoryStats pm = memoryManager.getProcessStats(proc.second);     // proc.second is the process id
        out << left << setw(12) << proc.first << " " << pm.physicalMemory << "B\n";     // name, then its memory in bytes
    }
    out << "---------------------------------------------\n";

    lock_guard<mutex> consoleLock(inputMutex);          // lock the console so the marquee can't mix into text
    cout << out.str() << endl;
}

// ============================================================
// VMSTAT (main menu)
// ============================================================
void printVmstat() {
    MemoryStats mem = memoryManager.getStats();         // memory numbers: total, used, free, pages in/out
    ProcessSummary summary = summarizeProcesses();      // process numbers: how many active / inactive

    uint64_t activeTicks = getActiveCpuTicks();         // ticks where a core was busy executing
    uint64_t idleTicks = getIdleCpuTicks();             // ticks where a core had nothing to do

    ostringstream out;                                  // build the report here, then print it at once
    vmstatLine(out, mem.totalMemory, "bytes total memory");             // all the physical memory
    vmstatLine(out, mem.usedMemory, "bytes used memory");               // memory in frames that are occupied
    vmstatLine(out, mem.freeMemory, "bytes free memory");               // memory in frames that are still empty
    vmstatLine(out, idleTicks, "idle cpu ticks");                       // time the cores spent idle
    vmstatLine(out, activeTicks, "active cpu ticks");                   // time the cores spent working
    vmstatLine(out, activeTicks + idleTicks, "total cpu ticks");        // idle + active = all ticks that passed
    vmstatLine(out, mem.pagesPagedIn, "pages paged in");                // pages loaded from the backing store into memory
    vmstatLine(out, mem.pagesPagedOut, "pages paged out");              // pages sent from memory to the backing store
    vmstatLine(out, summary.activeProcesses, "active processes");       // processes that haven't finished
    vmstatLine(out, summary.inactiveProcesses, "inactive processes");   // processes that have finished

    lock_guard<mutex> consoleLock(inputMutex);          // lock the console so the marquee can't mix into our text
    cout << out.str() << endl;                          // print the finished report
}