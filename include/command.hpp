// Command is the parsed representation of a single REPL command.
// It decouples parsing from execution by storing the command verb and its arguments.
#pragma once

#include <string>
#include <vector>

// Command is intentionally minimal: one verb plus a flat argument list.
// That keeps the parser simple and avoids premature command hierarchies.
class Command {
public:
    Command(std::string name, std::vector<std::string> args);

    const std::string& name() const;
    const std::vector<std::string>& args() const;

private:
    std::string name_;
    std::vector<std::string> args_;
};
