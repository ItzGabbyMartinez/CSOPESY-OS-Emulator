#pragma once
#include <string>
#include <mutex>
#include <cstdint>

struct Process;

// updated to support dynamic core allocation from config.txt
extern int NUM_CORES; 

void createProcesses();
void printProcessList();

void startscheduler();          // starts the scheduler thread and the core threads
void stopscheduler();           // stops and joins all of them

// CPU tick counters read by vmstat (the core workers increment them)
uint64_t getActiveCpuTicks();   // ticks where a core executed an instruction
uint64_t getIdleCpuTicks();     // ticks where a core had nothing to run
uint64_t getTotalCpuTicks();    // total CPU ticks across cores

// new function prototypes for batch generation & reporting
void startbatchgenerator();
void stopbatchgenerator();
void generateReportUtil(const std::string& path = "csopesy-log.txt");

void enqueueProcess(Process* p); // adds a process to the ready queue
extern std::mutex processMutex;  // used to protect access to the ready queue