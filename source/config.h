#pragma once

#include <string>

struct Config {
    // MO1 - CPU Scheduling
    int numCpu;
    std::string scheduler;
    unsigned int quantumCycles;
    unsigned int batchProcessFreq;
    unsigned int minIns;
    unsigned int maxIns;
    unsigned int delaysPerExec;

    // MO2 - Memory Management
    unsigned int maxOverallMem;
    unsigned int memPerFrame;
    unsigned int minMemPerProc;
    unsigned int maxMemPerProc;
};

extern Config systemConfig;
extern bool isInitialized;

bool loadConfig(const std::string& filename);
bool isValidMemorySize(unsigned int size);