// parser.cpp implements the current command grammar:
// split by whitespace, first token is the command name, rest are arguments.
// This keeps the REPL predictable, but filenames and values cannot contain spaces yet.
#include "parser.hpp"

#include <sstream>
#include <utility>
#include <vector>

std::optional<Command> parse_command(const std::string& line) {
    std::istringstream iss(line);
    std::string name;

    // Empty or whitespace-only input is ignored by the caller rather than producing
    // an error; the REPL simply treats it as a no-op.
    if (!(iss >> name)) {
        return std::nullopt;
    }

    // Quoted strings are intentionally not handled yet, so each whitespace-separated
    // token becomes one positional argument.
    std::vector<std::string> args;
    std::string arg;
    while (iss >> arg) {
        args.push_back(arg);
    }

    return Command(std::move(name), std::move(args));
}
