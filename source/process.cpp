#include "process.h"
#include "config.h"
#include "util.h"
#include <cctype>
#include <chrono>
#include <ctime>
#include <random>
#include <sstream>
#include <iomanip>

using namespace std;

deque<Process> allProcesses;
mutex processListMutex;
static int nextProcessId = 1;

static string getViolationTimeHHMMSS() {
    static mutex timeMutex;
    time_t now = time(nullptr);
    tm local;
    {
        lock_guard<mutex> lock(timeMutex);
        tm* shared = localtime(&now);
        local = *shared;
    }
    char buf[16];
    strftime(buf, sizeof(buf), "%H:%M:%S", &local);
    return string(buf);
}

// makes a new process with an empty instruction list, the generator fills it in later
Process* createProcess(const string& name) {
    if (systemConfig.minMemPerProc == 0) {
        return createProcess(name, 64);
    }

    random_device rd;
    mt19937 gen(rd());
    vector<unsigned int> validSizes;
    for (unsigned int size = systemConfig.minMemPerProc;
         size <= systemConfig.maxMemPerProc && size <= 65536;
         size *= 2) {
        if (isValidMemorySize(size)) validSizes.push_back(size);
    }
    unsigned int size = validSizes.empty()
        ? 64
        : validSizes[uniform_int_distribution<size_t>(0, validSizes.size() - 1)(gen)];
    return createProcess(name, size);
}

Process* createProcess(const string& name, unsigned int memorySize) {
    lock_guard<mutex> lock(processListMutex);

    for (Process& p : allProcesses) {
        if (p.name == name) return nullptr;
    }

    allProcesses.emplace_back();
    Process& p = allProcesses.back();
    p.name = name;
    p.id = nextProcessId++;
    p.pc = 0;
    p.sleepTicksLeft = 0;
    p.state = "Waiting";
    p.coreId = -1;
    p.startTime = getTimestamp();
    p.memorySize = memorySize;
    p.nextSymbolAddress = 0;
    p.memoryViolation = false;
    p.violatedAddress = 0;
    p.violationTime.clear();

    if (memoryManager.isInitialized()) {
        memoryManager.registerProcess(p.id, memorySize);
    }
    return &p;
}

// finds an existing process by name in a thread-safe way
Process* findProcess(const string& name) {
    lock_guard<mutex> lock(processListMutex);
    for (Process& p : allProcesses) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

// turns FOR loops into plain repeated instructions so the worker only walks a flat list
void flattenInstructions(const vector<Instruction>& in, vector<Instruction>& out) {
    for (const Instruction& ins : in) {
        if (ins.type == FOR) {
            for (int i = 0; i < ins.value; i++)     // repeat the body 'value' times
                flattenInstructions(ins.body, out); // recursive, so nested FORs work too
        } else {
            out.push_back(ins);
        }
    }
}

/*

resolve: Evaluates an argument string, determines if it is a literal number
or a variable name, and returns its corresponding integer value.
- If arg is empty, returns 0.
- If arg starts with a digit, it converts the numeric string to an int using stoi().
- Otherwise, it treats arg as a variable name and looks it up in p.vars. 
   Note: std::map::operator[] automatically creates the variable with a default 
   value of 0 if it has not been declared yet.

*/
static int resolve(Process& p, const string& arg) {
    if (arg.empty()) return 0;
    if (arg.size() > 2 && arg[0] == '0' &&
        (arg[1] == 'x' || arg[1] == 'X')) {
        try {
            return (int)stoul(arg, nullptr, 16);
        } catch (...) {
            return 0;
        }
    }
    if (isdigit((unsigned char)arg[0]) || arg[0] == '-') {
        try { return stoi(arg); } catch (...) { return 0; }
    }
    return p.vars[arg];
}

// keeps the value inside uint16 range, done in int so 3 - 5 doesn't wrap to 65534
static uint16_t clamp16(int v) {
    if (v < 0) return 0;
    if (v > 65535) return 65535;
    return (uint16_t)v;
}

// runs one instruction (one CPU tick). The caller (core worker) must hold processMutex
static bool allocateSymbol(Process& p, const string& name) {
    if (p.vars.find(name) != p.vars.end()) return true;
    if (p.vars.size() >= 32 || p.nextSymbolAddress + 2 > 64) return false;
    p.varAddresses[name] = p.nextSymbolAddress;
    p.nextSymbolAddress += 2;
    p.vars[name] = 0;
    return true;
}

static bool initializeSymbol(Process& p, const string& name, uint16_t value) {
    if (p.vars.find(name) == p.vars.end() && !allocateSymbol(p, name))
        return true; // limit reached: declaration is ignored

    p.vars[name] = value;
    unsigned int address = p.varAddresses[name];
    if (address + 2 > 64 || !memoryManager.isInitialized()) return true;

    MemoryAccessStatus status =
        memoryManager.writeMemory(p.id, address, value);
    if (status == MemoryAccessStatus::INVALID_ADDRESS ||
        status == MemoryAccessStatus::PROCESS_NOT_FOUND) {
        p.memoryViolation = true;
        p.violatedAddress = address;
        p.violationTime = getViolationTimeHHMMSS();
        p.state = "Memory Violation";
        return true;
    }
    return status == MemoryAccessStatus::SUCCESS;
}

static bool persistVariable(Process& p, const string& name) {
    auto symbol = p.varAddresses.find(name);
    if (symbol == p.varAddresses.end() || !memoryManager.isInitialized()) return true;

    MemoryAccessStatus status =
        memoryManager.writeMemory(p.id, symbol->second, p.vars[name]);
    if (status == MemoryAccessStatus::INVALID_ADDRESS ||
        status == MemoryAccessStatus::PROCESS_NOT_FOUND) {
        p.memoryViolation = true;
        p.violatedAddress = symbol->second;
        p.violationTime = getViolationTimeHHMMSS();
        p.state = "Memory Violation";
        return true;
    }
    return status == MemoryAccessStatus::SUCCESS;
}

bool executeNextDetailed(Process& p) {
    if (p.memoryViolation) return true;
    if (p.pc >= (int)p.instructions.size()) return true;    // nothing left to run

    Instruction& ins = p.instructions[p.pc];

    switch (ins.type) {
        case DECLARE: {
            if (!initializeSymbol(p, ins.var1, clamp16(ins.value)))
                return false;
            if (p.memoryViolation) return true;
            break;
        }
        case ADD:
            if (!allocateSymbol(p, ins.var1) && p.vars.find(ins.var1) == p.vars.end())
                break;
            p.vars[ins.var1] = clamp16(resolve(p, ins.arg2) + resolve(p, ins.arg3));
            if (!persistVariable(p, ins.var1))
                return false;
            if (p.memoryViolation) return true;
            break;
        case SUBTRACT:
            if (!allocateSymbol(p, ins.var1) && p.vars.find(ins.var1) == p.vars.end())
                break;
            p.vars[ins.var1] = clamp16(resolve(p, ins.arg2) - resolve(p, ins.arg3));
            if (!persistVariable(p, ins.var1))
                return false;
            if (p.memoryViolation) return true;
            break;
        case PRINT: {
            string out = ins.msg;
            if (!ins.arg2.empty()) out += to_string(resolve(p, ins.arg2));
            p.logs.push_back("(" + getTimestamp() + ") Core:" + to_string(p.coreId) + " \"" + out + "\"");
            break;
        }
        case SLEEP:
            p.sleepTicksLeft = ins.value;
            p.state = "Sleeping";
            break;
        case FOR:                                   // already flattened at creation, nothing to do
            break;
        case READ: {
            uint16_t value = 0;
            if (memoryManager.isInitialized()) {
                MemoryAccessStatus status =
                    memoryManager.readMemory(p.id, ins.memoryAddress, value);
                if (status == MemoryAccessStatus::INVALID_ADDRESS ||
                    status == MemoryAccessStatus::PROCESS_NOT_FOUND) {
                    p.memoryViolation = true;
                    p.violatedAddress = ins.memoryAddress;
                    p.violationTime = getViolationTimeHHMMSS();
                    p.state = "Memory Violation";
                    return true;
                }
                if (status != MemoryAccessStatus::SUCCESS)
                    return false;
            }

            if (allocateSymbol(p, ins.var1)) {
                p.vars[ins.var1] = value;
                if (!persistVariable(p, ins.var1))
                    return false;
                if (p.memoryViolation) return true;
            }
            break;
        }
        case WRITE: {
            uint16_t value = ins.arg2.empty()
                ? clamp16(ins.value)
                : clamp16(resolve(p, ins.arg2));
            if (memoryManager.isInitialized()) {
                MemoryAccessStatus status =
                    memoryManager.writeMemory(p.id, ins.memoryAddress, value);
                if (status == MemoryAccessStatus::INVALID_ADDRESS ||
                    status == MemoryAccessStatus::PROCESS_NOT_FOUND) {
                    p.memoryViolation = true;
                    p.violatedAddress = ins.memoryAddress;
                    p.violationTime = getViolationTimeHHMMSS();
                    p.state = "Memory Violation";
                    return true;
                }
                if (status != MemoryAccessStatus::SUCCESS)
                    return false;
            }
            break;
        }
    }

    p.pc++;                                         // move to the next instruction
    return p.pc >= (int)p.instructions.size();
}

bool executeNext(Process& p) {
    return executeNextDetailed(p);
}

// Generates random instructions for a process based on config.txt parameters (min-ins / max-ins)
void generateRandomInstructions(Process& p) {
    random_device rd;
    mt19937 gen(rd());
    uniform_int_distribution<int> targetDist(systemConfig.minIns, systemConfig.maxIns);
    uniform_int_distribution<int> typeDist(0, 6); // PRINT, DECLARE, ADD, SUBTRACT, SLEEP, READ, WRITE

    int targetCount = targetDist(gen);
    vector<Instruction> rawInstructions;

    while ((int)rawInstructions.size() < targetCount) {
        int t = typeDist(gen);
        Instruction ins;
        if (t == 0) {
            ins.type = PRINT;
            ins.msg = "Hello world from " + p.name + "!";
        } else if (t == 1) {
            ins.type = DECLARE;
            ins.var1 = "x" + to_string(rawInstructions.size());
            uniform_int_distribution<int> valDist(0, 100);
            ins.value = valDist(gen);
        } else if (t == 2) {
            ins.type = ADD;
            ins.var1 = "y" + to_string(rawInstructions.size());
            ins.arg2 = "5";
            ins.arg3 = "10";
        } else if (t == 3) {
            ins.type = SUBTRACT;
            ins.var1 = "z" + to_string(rawInstructions.size());
            ins.arg2 = "20";
            ins.arg3 = "5";
        } else if (t == 4) {
            ins.type = SLEEP;
            uniform_int_distribution<int> sleepDist(1, 10); // uint8 ticks
            ins.value = sleepDist(gen);
        } else if (t == 5) {
            ins.type = READ;
            ins.var1 = "var" + to_string(rawInstructions.size());
            uniform_int_distribution<unsigned int> addressDist(
                0, max(0u, p.memorySize - 2));
            ins.memoryAddress = addressDist(gen);
        } else {
            ins.type = WRITE;
            uniform_int_distribution<unsigned int> addressDist(
                0, max(0u, p.memorySize - 2));
            ins.memoryAddress = addressDist(gen);
            uniform_int_distribution<int> valDist(0, 65535);
            ins.value = valDist(gen);
            ins.arg2 = "";
        }
        rawInstructions.push_back(ins);
    }

    flattenInstructions(rawInstructions, p.instructions);
}

static string trimInstruction(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

bool parseInstructionString(const string& text,
                            vector<Instruction>& instructions) {
    instructions.clear();
    if (text.empty()) return false;

    stringstream ss(text);
    string item;
    vector<string> parts;
    while (getline(ss, item, ';')) {
        item = trimInstruction(item);
        if (!item.empty()) parts.push_back(item);
    }

    if (parts.empty() || parts.size() > 50) return false;

    for (const string& part : parts) {
        istringstream insStream(part);
        string op;
        insStream >> op;

        for (char& c : op) c = (char)toupper((unsigned char)c);

        Instruction ins;

        if (op == "DECLARE") {
            ins.type = DECLARE;
            insStream >> ins.var1 >> ins.value;
            if (ins.var1.empty() || insStream.fail()) return false;
            ins.value = (int)clamp16(ins.value);
        } else if (op == "ADD" || op == "SUBTRACT") {
            ins.type = (op == "ADD") ? ADD : SUBTRACT;
            insStream >> ins.var1 >> ins.arg2 >> ins.arg3;
            if (ins.var1.empty() || ins.arg2.empty() || ins.arg3.empty())
                return false;
        } else if (op == "SLEEP") {
            ins.type = SLEEP;
            insStream >> ins.value;
            if (insStream.fail() || ins.value < 0) return false;
        } else if (op == "PRINT") {
            ins.type = PRINT;
            size_t open = part.find('(');
            size_t close = part.rfind(')');
            if (open == string::npos || close == string::npos || close <= open)
                return false;

            string expression = trimInstruction(
                part.substr(open + 1, close - open - 1));

            size_t plus = expression.find('+');
            if (plus != string::npos) {
                ins.msg = trimInstruction(expression.substr(0, plus));
                ins.arg2 = trimInstruction(expression.substr(plus + 1));
                if (ins.msg.size() >= 2 &&
                    ins.msg.front() == '"' &&
                    ins.msg.back() == '"') {
                    ins.msg = ins.msg.substr(1, ins.msg.size() - 2);
                }
            } else {
                ins.msg = expression;
                if (ins.msg.size() >= 2 &&
                    ins.msg.front() == '"' &&
                    ins.msg.back() == '"') {
                    ins.msg = ins.msg.substr(1, ins.msg.size() - 2);
                } else {
                    ins.arg2 = ins.msg;
                    ins.msg.clear();
                }
            }
        } else if (op == "READ") {
            ins.type = READ;
            string address;
            insStream >> ins.var1 >> address;
            if (ins.var1.empty() || address.empty()) return false;
            try {
                ins.memoryAddress = (unsigned int)stoul(address, nullptr, 16);
            } catch (...) {
                return false;
            }
        } else if (op == "WRITE") {
            ins.type = WRITE;
            string address;
            insStream >> address >> ins.arg2;
            if (address.empty() || ins.arg2.empty()) return false;
            try {
                ins.memoryAddress = (unsigned int)stoul(address, nullptr, 16);
            } catch (...) {
                return false;
            }
            if (isdigit((unsigned char)ins.arg2[0]) || ins.arg2[0] == '-') {
                try {
                    ins.value = stoi(ins.arg2);
                    ins.arg2.clear();
                } catch (...) {
                    return false;
                }
            }
        } else {
            return false;
        }

        instructions.push_back(ins);
    }

    return true;
}