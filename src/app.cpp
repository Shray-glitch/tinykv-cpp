// app.cpp implements the TinyKV interactive shell and command dispatch.
// Storage remains the source of truth for data, TTL, and persistence rules;
// this file is mainly responsible for argument validation and user-facing output.
#include "app.hpp"
#include "parser.hpp"

#include <iostream>
#include <optional>
#include <string>
#include <vector>

void TinyKVApp::run() {
    std::string line;

    // Simple synchronous REPL loop. Commands are read one line at a time and
    // executed immediately; there is no batching or asynchronous processing.
    while (true) {
        std::cout << "tinykv> ";

        if (!std::getline(std::cin, line)) {
            std::cout << "\n";
            break;
        }

        if (line == "QUIT" || line == "EXIT") {
            break;
        }

        if (line.empty()) {
            continue;
        }

        handle_line(line);
    }
}

void TinyKVApp::handle_line(const std::string& line) {
    const std::optional<Command> parsed = parse_command(line);
    if (!parsed.has_value()) {
        return;
    }

    // Dispatch stays flat and explicit while the command set is still small.
    // For a compact project, this is easier to scan than a more abstract registry.
    const Command& command = *parsed;
    const std::string& name = command.name();
    const std::vector<std::string>& args = command.args();

    if (name == "SET") {
        if (args.size() != 2) {
            std::cout << "Usage: SET <key> <value>\n";
            return;
        }

        storage_.set(args[0], args[1]);
        std::cout << "Stored\n";
        return;
    }

    if (name == "GET") {
        if (args.size() != 1) {
            std::cout << "Usage: GET <key>\n";
            return;
        }

        const std::string* value = storage_.get(args[0]);
        if (value == nullptr) {
            std::cout << "(nil)\n";
        } else {
            std::cout << *value << "\n";
        }
        return;
    }

    if (name == "DEL") {
        if (args.size() != 1) {
            std::cout << "Usage: DEL <key>\n";
            return;
        }

        const bool deleted = storage_.del(args[0]);
        std::cout << (deleted ? "1" : "0") << "\n";
        return;
    }

    if (name == "EXISTS") {
        if (args.size() != 1) {
            std::cout << "Usage: EXISTS <key>\n";
            return;
        }

        const bool found = storage_.exists(args[0]);
        std::cout << (found ? "1" : "0") << "\n";
        return;
    }

    if (name == "COUNT") {
        std::cout << storage_.count() << "\n";
        return;
    }

    if (name == "UPDATE") {
        if (args.size() != 2) {
            std::cout << "Usage: UPDATE <key> <value>\n";
            return;
        }

        const bool updated = storage_.update(args[0], args[1]);
        std::cout << (updated ? "Updated\n" : "Key not found\n");
        return;
    }

    if (name == "KEYS") {
        const std::vector<std::string> keys = storage_.keys();
        // The current CLI prints one key per line with no additional formatting.
        for (const auto& key : keys) {
            std::cout << key << "\n";
        }
        return;
    }

    if (name == "CLEAR") {
        storage_.clear();
        std::cout << "Cleared\n";
        return;
    }

    if (name == "EXPIRE") {
        if (args.size() != 2) {
            std::cout << "Usage: EXPIRE <key> <seconds>\n";
            return;
        }

        std::size_t seconds = 0;
        try {
            // Reject partially parsed values such as "10abc" so EXPIRE has a strict
            // integer contract at the CLI boundary.
            std::size_t consumed = 0;
            seconds = std::stoull(args[1], &consumed);
            if (consumed != args[1].size()) {
                std::cout << "Usage: EXPIRE <key> <seconds>\n";
                return;
            }
        } catch (...) {
            std::cout << "Usage: EXPIRE <key> <seconds>\n";
            return;
        }

        const bool updated = storage_.expire(args[0], seconds);
        std::cout << (updated ? "1" : "0") << "\n";
        return;
    }

    if (name == "TTL") {
        if (args.size() != 1) {
            std::cout << "Usage: TTL <key>\n";
            return;
        }

        // Storage owns the TTL contract: -2 missing/expired, -1 no expiry, >= 0 remaining.
        std::cout << storage_.ttl(args[0]) << "\n";
        return;
    }

    if (name == "SAVE") {
        if (args.size() != 1) {
            std::cout << "Usage: SAVE <filename>\n";
            return;
        }

        const bool saved = storage_.save(args[0]);
        std::cout << (saved ? "Saved\n" : "Save failed\n");
        return;
    }

    if (name == "LOAD") {
        if (args.size() != 1) {
            std::cout << "Usage: LOAD <filename>\n";
            return;
        }

        const bool loaded = storage_.load(args[0]);
        std::cout << (loaded ? "Loaded\n" : "Load failed\n");
        return;
    }

    std::cout << "Unknown command: " << name << "\n";
}
