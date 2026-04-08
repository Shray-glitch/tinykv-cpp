// Parser converts a raw REPL line into a Command value.
// The current grammar is intentionally simple: split on whitespace only,
// with no quoting or escaping at the command-line layer yet.
#pragma once

#include "command.hpp"

#include <optional>
#include <string>

// Returns std::nullopt for empty or whitespace-only input.
std::optional<Command> parse_command(const std::string& line);
