#pragma once

// ============================================================
// CPU & MEMORY REPORTING
// ============================================================

// Main-menu "process-smi": CPU utilization, memory usage and the
// running processes with the memory each one is using.
void printMainProcessSmi();

// Main-menu "vmstat": total/used/free memory, CPU ticks, pages paged in/out
// and the number of active/inactive processes.
void printVmstat();