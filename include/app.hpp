// TinyKVApp owns the interactive REPL loop and command dispatch.
// It translates parsed commands into Storage calls and prints user-facing results.
#pragma once

#include "storage.hpp"
#include <string>

// TinyKVApp is the top-level CLI entry point for the key-value store.
// The class intentionally stays thin: storage semantics live in Storage.
class TinyKVApp {
public:
    void run();

private:
    // Parses and executes a single command line from the REPL.
    void handle_line(const std::string& line);

    Storage storage_;
};
