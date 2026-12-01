#include "../source/config.h"

#include <fstream>
#include <iostream>
#include <string>
#include <cstdio>

using namespace std;

int passed = 0;
int failed = 0;

const string TEST_FILE = "test_config.txt";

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

void writeConfig(const string& content)
{
    ofstream file(TEST_FILE);
    file << content;
    file.close();
}

string validConfig(
    int cpu = 4,
    const string& scheduler = "fcfs",
    unsigned int quantum = 5,
    unsigned int batch = 1,
    unsigned int minIns = 1000,
    unsigned int maxIns = 2000,
    unsigned int delay = 0,
    unsigned int totalMem = 16384,
    unsigned int frameSize = 256,
    unsigned int minMem = 1024,
    unsigned int maxMem = 4096)
{
    return
        "num-cpu " + to_string(cpu) + "\n" +
        "scheduler " + scheduler + "\n" +
        "quantum-cycles " + to_string(quantum) + "\n" +
        "batch-process-freq " + to_string(batch) + "\n" +
        "min-ins " + to_string(minIns) + "\n" +
        "max-ins " + to_string(maxIns) + "\n" +
        "delays-per-exec " + to_string(delay) + "\n" +
        "max-overall-mem " + to_string(totalMem) + "\n" +
        "mem-per-frame " + to_string(frameSize) + "\n" +
        "min-mem-per-proc " + to_string(minMem) + "\n" +
        "max-mem-per-proc " + to_string(maxMem) + "\n";
}


// ============================================================
// VALID CONFIGURATION TESTS
// ============================================================

void testValidFCFS()
{
    writeConfig(validConfig(4, "fcfs"));

    expect(
        loadConfig(TEST_FILE),
        "Valid FCFS configuration"
    );
}

void testValidRR()
{
    writeConfig(validConfig(4, "rr"));

    expect(
        loadConfig(TEST_FILE),
        "Valid Round Robin configuration"
    );
}


void testQuotedFCFS()
{
    writeConfig(validConfig(4, "\"fcfs\""));

    bool loaded = loadConfig(TEST_FILE);

    expect(
        loaded && systemConfig.scheduler == "fcfs",
        "Accept quoted FCFS scheduler"
    );
}

void testQuotedRR()
{
    writeConfig(validConfig(4, "\"rr\""));

    bool loaded = loadConfig(TEST_FILE);

    expect(
        loaded && systemConfig.scheduler == "rr",
        "Accept quoted Round Robin scheduler"
    );
}


void testMinimumCPU()
{
    writeConfig(validConfig(1));

    expect(
        loadConfig(TEST_FILE),
        "Minimum CPU count (1)"
    );
}

void testMaximumCPU()
{
    writeConfig(validConfig(128));

    expect(
        loadConfig(TEST_FILE),
        "Maximum CPU count (128)"
    );
}

void testZeroDelay()
{
    writeConfig(validConfig(4, "fcfs", 5, 1, 1000, 2000, 0));

    expect(
        loadConfig(TEST_FILE),
        "Zero delays-per-exec is valid"
    );
}


void testSingularDelayParameter()
{
    string config = validConfig();

    size_t pos = config.find("delays-per-exec");
    config.replace(pos, string("delays-per-exec").size(),
                   "delay-per-exec");

    writeConfig(config);

    bool loaded = loadConfig(TEST_FILE);

    expect(
        loaded && systemConfig.delaysPerExec == 0,
        "Accept singular delay-per-exec parameter"
    );
}

void testPluralDelayParameter()
{
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 2));

    bool loaded = loadConfig(TEST_FILE);

    expect(
        loaded && systemConfig.delaysPerExec == 2,
        "Accept plural delays-per-exec parameter"
    );
}



// ============================================================
// INVALID VALUE TESTS
// ============================================================

void testCPUTooLow()
{
    writeConfig(validConfig(0));

    expect(
        !loadConfig(TEST_FILE),
        "Reject num-cpu below minimum"
    );
}

void testCPUTooHigh()
{
    writeConfig(validConfig(129));

    expect(
        !loadConfig(TEST_FILE),
        "Reject num-cpu above maximum"
    );
}

void testInvalidScheduler()
{
    writeConfig(validConfig(4, "invalid"));

    expect(
        !loadConfig(TEST_FILE),
        "Reject invalid scheduler"
    );
}

void testInvalidQuotedScheduler()
{
    writeConfig(validConfig(4, "\"invalid\""));

    expect(
        !loadConfig(TEST_FILE),
        "Reject invalid quoted scheduler"
    );
}

void testZeroQuantum()
{
    writeConfig(validConfig(4, "rr", 0));

    expect(
        !loadConfig(TEST_FILE),
        "Reject zero quantum-cycles"
    );
}

void testZeroBatchFrequency()
{
    writeConfig(validConfig(4, "fcfs", 5, 0));

    expect(
        !loadConfig(TEST_FILE),
        "Reject zero batch-process-freq"
    );
}

void testZeroMinInstructions()
{
    writeConfig(validConfig(4, "fcfs", 5, 1, 0, 2000));

    expect(
        !loadConfig(TEST_FILE),
        "Reject zero min-ins"
    );
}

void testZeroMaxInstructions()
{
    writeConfig(validConfig(4, "fcfs", 5, 1, 1000, 0));

    expect(
        !loadConfig(TEST_FILE),
        "Reject zero max-ins"
    );
}

void testInvalidInstructionRange()
{
    writeConfig(validConfig(4, "fcfs", 5, 1, 2000, 1000));

    expect(
        !loadConfig(TEST_FILE),
        "Reject min-ins greater than max-ins"
    );
}


// ============================================================
// MALFORMED CONFIGURATION TESTS
// ============================================================

void testMissingParameter()
{
    writeConfig(
        "num-cpu 4\n"
        "scheduler fcfs\n"
        "quantum-cycles 5\n"
        "batch-process-freq 1\n"
        "min-ins 1000\n"
        "max-ins 2000\n"
        // delays-per-exec intentionally missing
    );

    expect(
        !loadConfig(TEST_FILE),
        "Reject missing configuration parameter"
    );
}

void testEmptyConfig()
{
    writeConfig("");

    expect(
        !loadConfig(TEST_FILE),
        "Reject empty configuration file"
    );
}

void testMissingFile()
{
    remove("file_that_does_not_exist.txt");

    expect(
        !loadConfig("file_that_does_not_exist.txt"),
        "Reject missing configuration file"
    );
}

void testUnknownParameter()
{
    writeConfig(
        validConfig() +
        "random-setting 123\n"
    );

    expect(
        !loadConfig(TEST_FILE),
        "Reject unknown configuration parameter"
    );
}

void testNonNumericCPU()
{
    writeConfig(
        "num-cpu hello\n"
        "scheduler fcfs\n"
        "quantum-cycles 5\n"
        "batch-process-freq 1\n"
        "min-ins 1000\n"
        "max-ins 2000\n"
        "delays-per-exec 0\n"
    );

    expect(
        !loadConfig(TEST_FILE),
        "Reject non-numeric num-cpu"
    );
}

void testDuplicateParameter()
{
    writeConfig(
        validConfig() +
        "num-cpu 8\n"
    );

    expect(
        !loadConfig(TEST_FILE),
        "Reject duplicate configuration parameter"
    );
}

void testDuplicateDelayAliases()
{
    writeConfig(
        validConfig() +
        "delay-per-exec 1\n"
    );

    expect(
        !loadConfig(TEST_FILE),
        "Reject duplicate delay parameter aliases"
    );
}


// ============================================================
// VALUE VERIFICATION
// ============================================================

void testLoadedValues()
{
    writeConfig(
        validConfig(8, "rr", 10, 3, 500, 1500, 2)
    );

    bool loaded = loadConfig(TEST_FILE);

    bool valuesCorrect =
        loaded &&
        systemConfig.numCpu == 8 &&
        systemConfig.scheduler == "rr" &&
        systemConfig.quantumCycles == 10 &&
        systemConfig.batchProcessFreq == 3 &&
        systemConfig.minIns == 500 &&
        systemConfig.maxIns == 1500 &&
        systemConfig.delaysPerExec == 2;

    expect(
        valuesCorrect,
        "Configuration values are stored correctly"
    );
}


// ============================================================
// MAIN TEST RUNNER
// ============================================================

int main()
{
    cout << "============================================" << endl;
    cout << "       NekOS Configuration Test Suite       " << endl;
    cout << "============================================" << endl << endl;


    cout << "--- Valid Configurations ---" << endl;
    testValidFCFS();
    testValidRR();
    testQuotedFCFS();
    testQuotedRR();
    testMinimumCPU();
    testMaximumCPU();
    testZeroDelay();
    testSingularDelayParameter();
    testPluralDelayParameter();

    cout << endl << "--- Invalid Values ---" << endl;
    testCPUTooLow();
    testCPUTooHigh();
    testInvalidScheduler();
    testInvalidQuotedScheduler();
    testZeroQuantum();
    testZeroBatchFrequency();
    testZeroMinInstructions();
    testZeroMaxInstructions();
    testInvalidInstructionRange();

    cout << endl << "--- Malformed Configurations ---" << endl;
    testMissingParameter();
    testEmptyConfig();
    testMissingFile();
    testUnknownParameter();
    testNonNumericCPU();
    testDuplicateParameter();
    testDuplicateDelayAliases();

    cout << endl << "--- Value Verification ---" << endl;
    testLoadedValues();

    // ============================================
    // MO2 - Memory Configuration Tests
    // ============================================

    cout << "\n--- MO2 Memory Configuration ---" << endl;

    // Valid memory configuration
    writeConfig(validConfig());
    expect(loadConfig(TEST_FILE),
        "Accept valid MO2 memory configuration");

    // Minimum memory boundary
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            64, 64, 64, 64));
    expect(loadConfig(TEST_FILE),
        "Accept minimum memory size (64 bytes)");

    // Maximum memory boundary
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            65536, 65536, 65536, 65536));
    expect(loadConfig(TEST_FILE),
        "Accept maximum memory size (65536 bytes)");

    // Memory below minimum
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            32, 64, 64, 64));
    expect(!loadConfig(TEST_FILE),
        "Reject memory below 64 bytes");

    // Memory above maximum
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            131072, 256, 1024, 4096));
    expect(!loadConfig(TEST_FILE),
        "Reject memory above 65536 bytes");

    // Memory is not a power of 2
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            10000, 256, 1024, 4096));
    expect(!loadConfig(TEST_FILE),
        "Reject non-power-of-two total memory");

    // Invalid frame size
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            16384, 100, 1024, 4096));
    expect(!loadConfig(TEST_FILE),
        "Reject non-power-of-two frame size");

    // Invalid minimum process memory
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            16384, 256, 1000, 4096));
    expect(!loadConfig(TEST_FILE),
        "Reject non-power-of-two minimum process memory");

    // Invalid maximum process memory
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            16384, 256, 1024, 5000));
    expect(!loadConfig(TEST_FILE),
        "Reject non-power-of-two maximum process memory");

    // Frame larger than physical memory
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            1024, 2048, 1024, 4096));
    expect(!loadConfig(TEST_FILE),
        "Reject frame larger than physical memory");

    // Invalid process memory range
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            16384, 256, 4096, 1024));
    expect(!loadConfig(TEST_FILE),
        "Reject minimum process memory greater than maximum");

    // Virtual memory larger than physical memory
    writeConfig(validConfig(4, "rr", 5, 1, 1000, 2000, 0,
                            1024, 256, 2048, 8192));
    expect(loadConfig(TEST_FILE),
        "Accept virtual memory larger than physical memory");

    // Missing memory parameter
    string missingMemory = validConfig();
    missingMemory.erase(missingMemory.find("max-mem-per-proc"));

    writeConfig(missingMemory);
    expect(!loadConfig(TEST_FILE),
        "Reject missing MO2 memory parameter");

    // Duplicate memory parameter
    writeConfig(validConfig() + "max-overall-mem 16384\n");
    expect(!loadConfig(TEST_FILE),
        "Reject duplicate memory parameter");

    // Verify stored memory configuration values
    writeConfig(validConfig());

    bool memoryConfigLoaded = loadConfig(TEST_FILE);

    expect(memoryConfigLoaded &&
        systemConfig.maxOverallMem == 16384 &&
        systemConfig.memPerFrame == 256 &&
        systemConfig.minMemPerProc == 1024 &&
        systemConfig.maxMemPerProc == 4096,
        "Memory configuration values are stored correctly");

    // Verify number of physical frames
    expect(memoryConfigLoaded &&
        systemConfig.maxOverallMem /
        systemConfig.memPerFrame == 64,
        "Correct number of physical memory frames");


    cout << endl;
    cout << "============================================" << endl;
    cout << "RESULT: " << passed << "/" << (passed + failed)
         << " tests passed" << endl;

    if (failed == 0) {
        cout << "All configuration tests passed!" << endl;
    }
    else {
        cout << failed << " test(s) failed." << endl;
    }

    cout << "============================================" << endl;

    remove(TEST_FILE.c_str());

    return failed == 0 ? 0 : 1;
}