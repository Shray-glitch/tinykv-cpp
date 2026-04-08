// command.cpp implements the small value type used by parser and app dispatch.
#include "command.hpp"

#include <utility>

Command::Command(std::string name, std::vector<std::string> args)
    : name_(std::move(name)), args_(std::move(args)) {}

const std::string& Command::name() const {
    return name_;
}

const std::vector<std::string>& Command::args() const {
    return args_;
}
