#include "screen.h"
#include "cli.h"
#include "util.h"
#include "scheduler.h"
#include "process.h"
#include "config.h"
#include "memory.h"
#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <cctype>
#include <mutex>
#include <iomanip>

using namespace std;

extern mutex inputMutex;    // the console lock, defined in cli.cpp

// the process whose screen the user is currently inside (nullptr = main menu)
static Process* currentScreen = nullptr;

// ============================================================
// SCREEN MULTIPLEXER & PROCESS CLI
// ============================================================

// > process-smi: prints the process name, ID and logs, then either
// > "Current instruction line / Lines of code" or "Finished!" when the process is done.
static void printProcessSmi(Process* p) {
    lock_guard<mutex> consoleLock(inputMutex);  // lock the console so the output doesn't get mixed with user input
    lock_guard<mutex> dataLock(processMutex);   // lock the process data so it doesn't change while we're printing it

    cout << "Process name: " << p->name << endl;
    cout << "ID: " << p->id << endl;
    cout << "Logs:" << endl;
    for (const string& line : p->logs) {
        cout << line << endl;
    }
    cout << endl;

    if (p->state == "Finished") {
        cout << "Finished!" << endl;
    } else {
        cout << "Current instruction line: " << p->pc << endl; // uses the index of the nect instruction to be executed
        cout << "Lines of code: " << p->instructions.size() << endl; 
    }
    cout << endl;
}

// ============================================================
// PLACEHOLDERS
// These are already linked to the screen commands, they dont do anything yett.
// ============================================================

// Called right after screen -s or screen -c creates a process, before it goes in the ready queue.
// TODO (Process Representation / memory/scheduler)

static void attachProcessMemory(Process* p, unsigned int memorySize) {
    if (p == nullptr) return;
    p->memorySize = memorySize;
    if (memoryManager.isInitialized()) {
        if (memoryManager.hasProcess(p->id)) {
            memoryManager.releaseProcess(p->id);
        }
        memoryManager.registerProcess(p->id, memorySize);
    }
}

// Used by screen -r. Returns true if the process was shut down by a memory access violation,
// and fills in the time (HH:MM:SS) and the hex address (for example "0x500") of that violation.
// Placeholder: returns false (no violation) until this is filled in.

static bool getViolationInfo(Process* p, string& time, string& address) {
    if (p == nullptr || !p->memoryViolation) {
        return false;           // no violations are recorded yet
    }
    time = p->violationTime;
    ostringstream oss;
    oss << "0x" << hex << p->violatedAddress;
    address = oss.str();
    return true;
}

// ============================================================
// HELPERS FOR screen -c: turn one instruction text into an Instruction
// ============================================================

// a variable name: starts with a letter or _, then letters, digits or _
static bool isVarName(const string& s) {
    if (s.empty()) return false;
    if (!isalpha(static_cast<unsigned char>(s[0])) && s[0] != '_') return false;
    for (char c : s) {
        if (!isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    }
    return true;
}

// a whole number made only of digits (at most 9 digits, so it always fits in an int)
static bool isWholeNumber(const string& s) {
    if (s.empty() || s.size() > 9) return false;
    for (char c : s) {
        if (!isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

// an ADD / SUBTRACT value is either a variable name or a number
static bool isOperand(const string& s) {
    return isVarName(s) || isWholeNumber(s);
}

// parses a hex memory address like 0x500
static bool parseHexAddress(const string& s, unsigned int& addr) {
    if (s.size() <= 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    for (size_t i = 2; i < s.size(); i++) {
        if (!isxdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    try {
        unsigned long val = stoul(s, nullptr, 16);
        if (val > 0xFFFFFFFFUL) return false;
        addr = static_cast<unsigned int>(val);
        return true;
    } catch (...) {
        return false;
    }
}

// splits "a b c" into the words a, b and c
static vector<string> splitWords(const string& s) {
    istringstream iss(s);
    vector<string> words;
    string word;
    while (iss >> word) words.push_back(word);
    return words;
}

// Turns one instruction text, like "ADD varA varA varB", into an Instruction.
// Returns false and puts the reason in "error" when the text is not a valid instruction.
static bool parseInstruction(const string& text, Instruction& out, string& error) {
    // the instruction name is the first word (letters only), the rest are its arguments
    size_t i = 0;
    while (i < text.size() && isalpha(static_cast<unsigned char>(text[i]))) i++;

    // opcode: operation code, what operation to to perform (DECLARE, ADD, SUBTRACT, PRINT, SLEEP, READ, WRITE)
    string opcode = text.substr(0, i);
    for (char& c : opcode) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));

    string rest = trim(text.substr(i));                 // everything after the name
    vector<string> words = splitWords(rest);

    if (opcode.empty()) {
        error = "the instruction name is missing";
        return false;
    }

    if (opcode == "DECLARE") {                          // DECLARE varA 10
        if (words.size() != 2 || !isVarName(words[0]) || !isWholeNumber(words[1])) {
            error = "DECLARE needs a variable name and a number, like DECLARE varA 10";
            return false;
        }
        out.type = DECLARE;
        out.var1 = words[0];
        out.value = stoi(words[1]);
        return true;
    }

    if (opcode == "ADD" || opcode == "SUBTRACT") {      // ADD varA varA varB
        if (words.size() != 3 || !isVarName(words[0]) || !isOperand(words[1]) || !isOperand(words[2])) {
            error = opcode + " needs a variable and two values, like " + opcode + " varA varA varB";
            return false;
        }
        out.type = (opcode == "ADD") ? ADD : SUBTRACT;
        out.var1 = words[0];
        out.arg2 = words[1];
        out.arg3 = words[2];
        return true;
    }

    if (opcode == "SLEEP") {                            // SLEEP 5
        if (words.size() != 1 || !isWholeNumber(words[0]) || stoi(words[0]) > 255) {
            error = "SLEEP needs a number from 0 to 255, like SLEEP 5";
            return false;
        }
        out.type = SLEEP;
        out.value = stoi(words[0]);
        return true;
    }

    if (opcode == "PRINT") {                            // PRINT("text") or PRINT("text" + varA)
        const string printError = "PRINT must look like PRINT(\"text\") or PRINT(\"text\" + variable)";

        if (rest.size() < 2 || rest.front() != '(' || rest.back() != ')') {
            error = printError;
            return false;
        }
        string inside = trim(rest.substr(1, rest.size() - 2));  // what is between the ( )

        if (inside.empty() || inside[0] != '"') {
            error = printError;
            return false;
        }
        size_t closing = inside.find('"', 1);           // the quote that ends the text
        if (closing == string::npos) {
            error = printError;
            return false;
        }

        string msg = inside.substr(1, closing - 1);     // the text, spaces kept as typed
        string after = trim(inside.substr(closing + 1));
        string var;                                     // the variable to add at the end, if any

        if (!after.empty()) {
            if (after[0] != '+') {
                error = printError;
                return false;
            }
            var = trim(after.substr(1));
            if (!isVarName(var)) {
                error = printError;
                return false;
            }
        }

        out.type = PRINT;
        out.msg = msg;
        out.arg2 = var;
        return true;
    }

    if (opcode == "READ" || opcode == "WRITE") {
        // TODO (Process Representation ): READ and WRITE need new InstrType values and fields
        // in process.h. When those exist, add them here, for example:
        //   READ varC 0x500   -> var1 = "varC", address = 0x500
        //   WRITE 0x500 varA  -> address = 0x500, value or variable = varA
        unsigned int addr = 0;
        if (opcode == "READ") {
            if (words.size() != 2 || !isVarName(words[0]) || !parseHexAddress(words[1], addr)) {
                error = "READ needs a variable name and a hex address, like READ varC 0x500";
                return false;
            }
            out.type = READ;
            out.var1 = words[0];
            out.memoryAddress = addr;
            return true;
        }
        else {
            if (words.size() != 2 || !parseHexAddress(words[0], addr) || !isOperand(words[1])) {
                error = "WRITE needs a hex address and a value or variable, like WRITE 0x500 varA";
                return false;
            }
            out.type = WRITE;
            out.memoryAddress = addr;
            if (isWholeNumber(words[1])) {
                out.value = stoi(words[1]);
                out.arg2.clear();
            } else {
                out.arg2 = words[1];
            }
            return true;
        }
    }

    error = "unknown instruction '" + opcode + "'";
    return false;
}

// Turns the text typed after "screen -s <name>" into a memory size in bytes.
// Returns true only when the text is a plain whole number that is a power of 2 from 64 to 65536.
static bool parseMemorySize(const string& text, unsigned int& size) {
    if (text.empty()) return false;                     // nothing was typed

    unsigned int value = 0;                             // build the number one digit at a time
    for (char c : text) {                               // look at every character
        if (!isdigit(static_cast<unsigned char>(c)))    // letters, signs, dots, "0x" and so on are not allowed
            return false;

        value = value * 10 + (c - '0');                 // add this digit to the number
        if (value > 65536) return false;                // already above the maximum, stop (also prevents overflow)
    }

    if (!isValidMemorySize(value)) return false;        // must be a power of 2 from 64 to 65536

    size = value;                                       // all good, give the number back
    return true;
}

// Splits the instruction text of screen -c at every ";" and returns the pieces.
// A ";" inside "quoted text" does not split, so PRINT("a;b") stays in one piece.
// Empty pieces (like the one after a trailing ";") are skipped.
static vector<string> splitInstructions(const string& text) {
    vector<string> pieces;                              // the finished instructions
    string current;                                     // the instruction being built
    bool inQuotes = false;                              // true while position is between a pair of "

    for (char c : text) {                               // look at every character
        if (c == '"') inQuotes = !inQuotes;             // a quote switches "inside quotes" on or off

        if (c == ';' && !inQuotes) {                    // a ; outside quotes ends the instruction
            string piece = trim(current);               // remove the spaces around it
            if (!piece.empty()) pieces.push_back(piece);    // keep it unless it is empty
            current.clear();                            // start the next instruction
        } else {
            current += c;                               // any other character belongs to the instruction
        }
    }

    string last = trim(current);                        // whatever is left after the last ;
    if (!last.empty()) pieces.push_back(last);

    return pieces;
}

// screen -c <process name> <process memory size> "<instructions>"
static void handleScreenC(const string& arg) {
    const string usage = "Usage: screen -c <process name> <process memory size> \"<instruction>; <instruction>; ...\"";

    istringstream iss(arg);
    string opt, name, sizeText;
    iss >> opt >> name >> sizeText;                     // opt is "-c"

    string rest;
    getline(iss, rest);                                 // everything after the size is the quoted instructions
    rest = trim(rest);

    if (name.empty() || sizeText.empty() || rest.empty()) {     // something is missing
        cout << "Input Error: screen -c needs a name, a memory size and the instructions." << endl;
        cout << usage << endl << endl;
        return;
    }

    for (char c : name) {                               // same name rule as screen -s
        if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') {
            cout << "Input Error: process name may only contain letters, digits, '_' and '-'." << endl;
            cout << endl;
            return;
        }
    }

    unsigned int memorySize = 0;
    if (!parseMemorySize(sizeText, memorySize)) {       // same size rule as screen -s
        cout << "Input Error: invalid memory allocation. "
             << "Size must be a power of 2 from 64 to 65536 bytes (2^6 to 2^16)." << endl;
        cout << endl;
        return;
    }

    // the instructions must be wrapped in one pair of double quotes
    if (rest.size() < 2 || rest.front() != '"' || rest.back() != '"') {
        cout << "Input Error: the instructions must be inside double quotes." << endl;
        cout << usage << endl << endl;
        return;
    }
    string text = rest.substr(1, rest.size() - 2);      // remove the outer quotes

    // typing \" inside the text means a quote character, so turn \" into "
    string unescaped;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size() && text[i + 1] == '"') {
            unescaped += '"';                           // keep just the quote
            i++;                                        // and skip the quote we already used
        } else {
            unescaped += text[i];
        }
    }

    // an odd number of quotes means one was never closed
    size_t quoteCount = 0;
    for (char c : unescaped) if (c == '"') quoteCount++;

    vector<string> instructions = splitInstructions(unescaped);

    if (quoteCount % 2 != 0 || instructions.empty() || instructions.size() > 50) {
        cout << "Input Error: invalid command. "
             << "A process needs 1 to 50 instructions separated by semicolons." << endl;
        cout << endl;
        return;
    }

    if (findProcess(name) != nullptr) {                 // do not reuse a name
        cout << "Error: a process named '" << name << "' already exists." << endl;
        cout << endl;
        return;
    }

    // turn every instruction text into a real Instruction, and stop at the first one that is not valid
    vector<Instruction> built;
    for (size_t i = 0; i < instructions.size(); i++) {
        Instruction ins;
        string error;
        if (!parseInstruction(instructions[i], ins, error)) {
            cout << "Input Error: invalid command. Instruction " << (i + 1)
                 << " (" << instructions[i] << "): " << error << "." << endl;
            cout << endl;
            return;
        }
        built.push_back(ins);
    }

    // everything is valid, so create the process the same way screen -s does
    Process* p = createProcess(name);
    if (p == nullptr) {                                 // someone else took the name a moment ago
        cout << "Error: a process named '" << name << "' already exists." << endl;
        cout << endl;
        return;
    }

    {
        lock_guard<mutex> lock(processMutex);
        p->instructions = built;                        // use the user's instructions, not random ones
    }
    attachProcessMemory(p, memorySize);                 // PLACEHOLDER: stores the size / registers the memory
    enqueueProcess(p);                                  // put it in the ready queue

    currentScreen = p;                                  // move into the new process screen
    clearscreen();
    printProcessSmi(currentScreen);
}

// handles: screen -s <name> and screen -r <name> and screen -ls
void handleScreenCommand(const string& arg) {
    istringstream iss(arg);
    // screen -c has quoted text with spaces in it, so it gets its own parsing
    if (arg == "-c" || arg.compare(0, 3, "-c ") == 0) {
        handleScreenC(arg);
        return;
    }

    string opt, name, sizeText, extra;
    iss >> opt >> name >> sizeText >> extra;    // screen -s <name> <size>, so sizeText is the memory size

    // 1) screen -ls
    if (opt == "-ls" && name.empty()) {
        printProcessList(); // lists all processes, both running and finished
        return;
    }

    // 2) screen -s / screen -r
    // screen -s needs a name AND a memory size
    if (opt == "-s" && !name.empty() && sizeText.empty()) {
        cout << "Input Error: screen -s requires a memory size. Usage: screen -s <process name> <process memory size>" << endl;
        cout << endl;
        return;
    }

    // -s needs exactly a name and a size, -r needs exactly a name
    if ((opt == "-s" && !name.empty() && !sizeText.empty() && extra.empty()) ||
        (opt == "-r" && !name.empty() && sizeText.empty())) {

        // check for valid input first
        for (char c : name) {
            if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') {
                cout << "Input Error: process name may only contain letters, digits, '_' and '-'." << endl;
                cout << endl;
                return;
            }
        }

        if (opt == "-s") {
            // the size must be a power of 2 from 64 to 65536 bytes. Check it BEFORE creating anything.
            unsigned int memorySize = 0;
            if (!parseMemorySize(sizeText, memorySize)) {
                cout << "Input Error: invalid memory allocation. "
                     << "Size must be a power of 2 from 64 to 65536 bytes (2^6 to 2^16)." << endl;
                cout << endl;
                return;
            }
            // (memorySize is stored and registered by attachProcessMemory below, once the process exists)

            // create a new process, give it random instructions, and put it in the ready queue
            Process* p = createProcess(name);
            if (p == nullptr) {
                cout << "Error: a process named '" << name << "' already exists." << endl;
                cout << endl;
                return;
            }

            {
                lock_guard<mutex> lock(processMutex);
                generateRandomInstructions(*p);}
            attachProcessMemory(p, memorySize);   // PLACEHOLDER: stores the size / registers the memory
            enqueueProcess(p);

            currentScreen = p; // move into the new process screen
        }
        else { 
            // reopen a process 
            Process* p = findProcess(name);
            bool finished = false;
            bool violated = false;                  // true if a memory access violation shut it down
            string violationTime, violationAddress; // when it happened (HH:MM:SS) and the bad address

            if (p != nullptr) { // process found, check if it's finished
                lock_guard<mutex> lock(processMutex);
                finished = (p->state == "Finished");
                violated = getViolationInfo(p, violationTime, violationAddress);
            }

            if (violated) { // shut down by a memory access violation: say why, instead of "not found"
                cout << "Process " << name << " shut down due to memory access violation error that occurred at "
                     << violationTime << ". " << violationAddress << " invalid." << endl;
                cout << endl;
                return;
            }

            if (p == nullptr || finished) { // process not found or already finished
                cout << "Process " << name << " not found." << endl;
                cout << endl;
                return;}

            currentScreen = p;
        }

        // move into the process screen: clear the console, then show the process info
        clearscreen();
        printProcessSmi(currentScreen);
        return;
    }

    // anything else BESIDES -s, -r, and -ls is not a valid screen command
    cout << "Input Error: invalid screen command." << endl;
    cout << "Usage: screen -s <process name> <process memory size> | screen -c <process name> <process memory size> \"<instructions>\" | screen -r <process name> | screen -ls" << endl;
    cout << endl;
}

// ============================================================
// INSIDE A PROCESS SCREEN (called by readcommand in cli.cpp)
// ============================================================

// true while the user is inside a process screen (after screen -s or screen -r)
bool isInProcessScreen() {
    return currentScreen != nullptr;
}

// only process-smi and exit are recognized (inside a process screen)
void handleProcessScreenCommand(const string& cmd) {
    if (cmd == "process-smi") {
        printProcessSmi(currentScreen);
    }
    else if (cmd == "exit") {
        currentScreen = nullptr;
        clearscreen();
        showheader();
    }
    else {
        cout << "Error: '" << cmd << "' is not recognized in a process screen. "
             << "Available commands: process-smi, exit" << endl;
        cout << endl;
    }
}