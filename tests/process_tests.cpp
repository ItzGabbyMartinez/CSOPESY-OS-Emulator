#include "../source/process.h"
#include "../source/config.h"
#include "../source/memory.h"

#include <iostream>
#include <string>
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

void resetTestState()
{
    lock_guard<mutex> lock(processListMutex);
    allProcesses.clear();
}

int main()
{
    cout << "============================================" << endl;
    cout << "          NekOS Process Test Suite          " << endl;
    cout << "============================================" << endl;

    const string BACKING_FILE = "test_process_backing.txt";

    systemConfig.numCpu = 2;
    systemConfig.scheduler = "fcfs";
    systemConfig.quantumCycles = 4;
    systemConfig.batchProcessFreq = 1;
    systemConfig.minIns = 5;
    systemConfig.maxIns = 10;
    systemConfig.delaysPerExec = 0;
    systemConfig.maxOverallMem = 1024;
    systemConfig.memPerFrame = 64;
    systemConfig.minMemPerProc = 64;
    systemConfig.maxMemPerProc = 256;

    // ============================================
    // Process Creation & Memory Registration
    // ============================================

    cout << "\n--- Process Creation & Memory ---" << endl;

    MemoryManager testMem(BACKING_FILE);
    testMem.initialize(1024, 64);

    // Note: createProcess in process.cpp uses global memoryManager;
    // initialize global memoryManager for end-to-end process memory checks
    memoryManager.initialize(1024, 64);

    Process* p1 = createProcess("proc_mem_test", 256);
    expect(p1 != nullptr, "Create process with explicit memory size");
    expect(p1 != nullptr && p1->memorySize == 256, "Process stores memorySize");
    expect(p1 != nullptr && memoryManager.hasProcess(p1->id),
           "Process is registered with memoryManager");

    Process* dup = createProcess("proc_mem_test", 256);
    expect(dup == nullptr, "Reject duplicate process name");

    // ============================================
    // Symbol Table (64 bytes, max 32 uint16 vars) & Clamping
    // ============================================

    cout << "\n--- Symbol Table & uint16 Clamping ---" << endl;

    Process* pSym = createProcess("proc_sym_test", 256);
    expect(pSym != nullptr, "Create process for symbol table tests");

    if (pSym != nullptr) {
        for (int i = 0; i < 35; i++) {
            Instruction decl;
            decl.type = DECLARE;
            decl.var1 = "v" + to_string(i);
            decl.value = i * 10;
            pSym->instructions.push_back(decl);
        }

        while (!executeNextDetailed(*pSym) && !pSym->memoryViolation) {
        }

        expect(pSym->vars.size() == 32,
               "Symbol table caps at maximum of 32 variables");
        expect(pSym->vars.find("v32") == pSym->vars.end(),
               "Declarations beyond 32nd variable are ignored");
        expect(pSym->nextSymbolAddress <= 64,
               "Symbol table stays within 64-byte segment");

        pSym->instructions.clear();
        pSym->pc = 0;

        Instruction subClamp;
        subClamp.type = SUBTRACT;
        subClamp.var1 = "v0";
        subClamp.arg2 = "5";
        subClamp.arg3 = "50";
        pSym->instructions.push_back(subClamp);

        Instruction addClamp;
        addClamp.type = ADD;
        addClamp.var1 = "v1";
        addClamp.arg2 = "65530";
        addClamp.arg3 = "100";
        pSym->instructions.push_back(addClamp);

        while (!executeNextDetailed(*pSym) && !pSym->memoryViolation) {
        }

        expect(pSym->vars["v0"] == 0,
               "Underflow clamps uint16 variable to 0");
        expect(pSym->vars["v1"] == 65535,
               "Overflow clamps uint16 variable to 65535");
    }

    // ============================================
    // READ and WRITE Instructions
    // ============================================

    cout << "\n--- READ and WRITE Instructions ---" << endl;

    Process* pRW = createProcess("proc_rw_test", 256);
    expect(pRW != nullptr, "Create process for READ/WRITE tests");

    if (pRW != nullptr) {
        Instruction readInit;
        readInit.type = READ;
        readInit.var1 = "initVal";
        readInit.memoryAddress = 0x80;
        pRW->instructions.push_back(readInit);

        Instruction writeVal;
        writeVal.type = WRITE;
        writeVal.memoryAddress = 0x80;
        writeVal.value = 4321;
        writeVal.arg2 = "";
        pRW->instructions.push_back(writeVal);

        Instruction readBack;
        readBack.type = READ;
        readBack.var1 = "outVal";
        readBack.memoryAddress = 0x80;
        pRW->instructions.push_back(readBack);

        while (!executeNextDetailed(*pRW) && !pRW->memoryViolation) {
        }

        expect(!pRW->memoryViolation, "Valid READ/WRITE does not trigger violation");
        expect(pRW->vars["initVal"] == 0, "READ from uninitialized address returns 0");
        expect(pRW->vars["outVal"] == 4321, "READ after WRITE retrieves written uint16 value");
    }

    // ============================================
    // Memory Access Violation Handling
    // ============================================

    cout << "\n--- Access Violation Handling ---" << endl;

    Process* pBad = createProcess("proc_bad_addr", 128);
    expect(pBad != nullptr, "Create process with 128-byte space");

    if (pBad != nullptr) {
        Instruction badWrite;
        badWrite.type = WRITE;
        badWrite.memoryAddress = 0x200; // outside 128 bytes
        badWrite.value = 99;
        badWrite.arg2 = "";
        pBad->instructions.push_back(badWrite);

        executeNextDetailed(*pBad);

        expect(pBad->memoryViolation,
               "Out-of-bounds WRITE sets memoryViolation");
        expect(pBad->violatedAddress == 0x200,
               "Records invalid virtual memory address");
        expect(!pBad->violationTime.empty(),
               "Records violation timestamp");
    }

    // ============================================
    // Random Instruction Generation with READ/WRITE
    // ============================================

    cout << "\n--- Random Instruction Generation ---" << endl;

    Process* pRand = createProcess("proc_rand_test", 256);
    expect(pRand != nullptr, "Create process for random instructions");

    if (pRand != nullptr) {
        systemConfig.minIns = 40;
        systemConfig.maxIns = 60;
        generateRandomInstructions(*pRand);

        bool hasRead = false;
        bool hasWrite = false;
        for (const Instruction& ins : pRand->instructions) {
            if (ins.type == READ) hasRead = true;
            if (ins.type == WRITE) hasWrite = true;
        }

        expect(!pRand->instructions.empty(),
               "Generated non-empty instruction list");
        expect(hasRead && hasWrite,
               "Random generator includes READ and WRITE instructions");
    }

    std::remove(BACKING_FILE.c_str());
    std::remove("csopesy-backing-store.txt");

    cout << "\n============================================" << endl;
    cout << "RESULT: " << passed << "/" << (passed + failed)
         << " tests passed" << endl;
    if (failed == 0) {
        cout << "All process tests passed!" << endl;
    }
    else {
        cout << failed << " test(s) failed." << endl;
    }
    cout << "============================================" << endl;

    return failed == 0 ? 0 : 1;
}