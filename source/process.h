#pragma once
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <mutex>
#include <cstdint>

#include "memory.h"

enum InstrType { PRINT, DECLARE, ADD, SUBTRACT, SLEEP, FOR, READ, WRITE };

struct Instruction {
    InstrType type = PRINT;
    std::string var1;               // DECLARE/ADD/SUBTRACT/READ: target variable
    std::string arg2;               // operand / PRINT optional var / WRITE value or var
    std::string arg3;               // ADD/SUBTRACT: second operand
    std::string msg;                // PRINT text
    int value = 0;                  // DECLARE: init value, SLEEP: ticks, FOR: repeat count, WRITE: literal value
    unsigned int memoryAddress = 0; // READ/WRITE: virtual address
    std::vector<Instruction> body;  // FOR: instructions inside loop
};

struct Process {
    std::string name;
    int id;
    std::vector<Instruction> instructions;
    int pc;
    std::map<std::string, uint16_t> vars;
    std::map<std::string, unsigned int> varAddresses;
    unsigned int memorySize = 0;
    unsigned int nextSymbolAddress = 0;
    bool memoryViolation = false;
    unsigned int violatedAddress = 0;
    std::string violationTime;
    std::vector<std::string> logs;
    int sleepTicksLeft;
    std::string state;              // "Waiting", "Running", "Sleeping" or "Finished"
    int coreId;
    std::string startTime;
};

extern std::deque<Process> allProcesses;
extern std::mutex processListMutex;

Process* createProcess(const std::string& name);
Process* createProcess(const std::string& name, unsigned int memorySize);
bool executeNext(Process& p);
bool executeNextDetailed(Process& p);
void flattenInstructions(const std::vector<Instruction>& in, std::vector<Instruction>& out);

Process* findProcess(const std::string& name);
void generateRandomInstructions(Process& p);