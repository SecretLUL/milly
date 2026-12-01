// Common entry point for both executables:
//   milly.exe   with console, for tests and tools (build/<type>/bin)
//   Milly.exe   windowed, the player launcher (project directory or release package)
#pragma once

// Runs the application with these launch options and returns the exit code (0 = ok, 2 = failed to start).
int millyMain(int argc, char** argv);
