#pragma once
#include <string>

// ============================================================
// SCREEN MULTIPLEXER & PROCESS CLI
// Everything about the "screen" command lives in screen.cpp.
// cli.cpp only calls the three functions below.
// ============================================================

// Handles the main-menu "screen" command. arg is everything typed after the word "screen"
// (screen -s, screen -c, screen -r and screen -ls).
void handleScreenCommand(const std::string& arg);

// true while the user is inside a process screen (after screen -s, screen -c or screen -r)
bool isInProcessScreen();

// Handles whatever is typed inside a process screen (process-smi or exit).
void handleProcessScreenCommand(const std::string& cmd);