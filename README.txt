CSOPESY MO2 - NekOS: Multitasking OS Emulator

GROUP MEMBERS
  - BANCORO, Maria Fides
  - DIMAUNAHAN, Chelsea Jei
  - MANALANG, Kennese Ross
  - MARTINEZ, Gabrielle

ENTRY POINT
  The main function is in source/main.cpp

HOW TO BUILD (inside the source folder)
  Visual Studio (Developer PowerShell / Developer Command Prompt):
    cl /EHsc /std:c++17 main.cpp cli.cpp util.cpp marquee.cpp scheduler.cpp process.cpp screen.cpp config.cpp memory.cpp backingstore.cpp report.cpp /Fe:csopesy.exe

  MinGW g++:
    g++ -std=c++17 main.cpp cli.cpp util.cpp marquee.cpp scheduler.cpp process.cpp screen.cpp config.cpp memory.cpp backingstore.cpp report.cpp -o csopesy.exe

HOW TO RUN
  1. Put config.txt in the same folder as csopesy.exe
  2. Run: csopesy.exe
  3. Type "initialize" first (only "initialize" and "exit" work before it)

CONFIG.TXT PARAMETERS
  num-cpu, scheduler (fcfs/rr), quantum-cycles, batch-process-freq,
  min-ins, max-ins, delays-per-exec,
  max-overall-mem, mem-per-frame, min-mem-per-proc, max-mem-per-proc
  (memory values must be powers of 2 from 64 to 65536)

COMMANDS
  initialize                              Load config.txt and start the OS
  screen -s <name> <memory size>          Create a process with random instructions
  screen -c <name> <memory size> "<instructions>"
                                          Create a process with your own instructions (1-50, separated by ;)
  screen -r <name>                        Reopen a running process
  screen -ls                              List running and finished processes
  scheduler-start                         Start generating processes automatically
  scheduler-stop                          Stop generating processes
  report-util                             Save CPU report to csopesy-log.txt
  process-smi                             Show CPU/memory usage and running processes
  vmstat                                  Show memory, CPU ticks, and paging statistics
  help                                    List all commands
  clear                                   Clear the screen
  exit                                    Leave a process screen / quit the program

  Inside a process screen: process-smi, exit

OUTPUT FILES
  csopesy-backing-store.txt   Pages swapped out of memory (backing store)
  csopesy-log.txt             Output of report-util