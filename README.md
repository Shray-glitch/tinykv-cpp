# TinyKV

TinyKV is a small single-process key-value store written in modern C++.

The project is intentionally scoped as a systems-oriented foundation project: it focuses on clean data ownership, command parsing, TTL semantics, text-based persistence, and deterministic testing. It is not a production database, distributed system, or performance benchmark.

## What It Currently Implements

TinyKV supports an interactive REPL with the following commands:

- `SET <key> <value>`
- `GET <key>`
- `DEL <key>`
- `EXISTS <key>`
- `COUNT`
- `UPDATE <key> <value>`
- `KEYS`
- `CLEAR`
- `EXPIRE <key> <seconds>`
- `TTL <key>`
- `SAVE <filename>`
- `LOAD <filename>`
- `QUIT` / `EXIT`

## Current Features

- In-memory key/value storage backed by `std::unordered_map`
- Parsed command representation via a dedicated `Command` value type
- TTL support with lazy expiration for point lookups and eager cleanup for full scans
- Text-based persistence with explicit file format parsing
- Deterministic storage tests using an injectable clock seam
- CMake-based build with CTest integration

## Architecture

The codebase is intentionally split into a few small components:

- `src/app.cpp`
  Implements the REPL loop and command dispatch. It validates CLI arguments and prints user-facing output.
- `src/parser.cpp`
  Converts a raw input line into a `Command` object. The current parser is whitespace-based and intentionally simple.
- `src/storage.cpp`
  Owns the actual data model and behavior: CRUD operations, TTL handling, persistence, escaping, and file parsing.

At a high level:

1. A line is read from standard input.
2. The parser converts it into a `Command`.
3. The app dispatch layer validates the argument shape.
4. `Storage` executes the operation and enforces data semantics.

This keeps the REPL logic thin while centralizing data rules in one place.

## TTL Behavior

Each stored key maps to an `Entry`:

- `value`
- optional absolute expiration timestamp

Current TTL semantics:

- `EXPIRE <key> <seconds>` sets expiration to `now + seconds`
- `TTL <key>` returns:
  - `-2` for missing or expired keys
  - `-1` for keys with no expiration
  - remaining whole seconds otherwise
- Expired keys are treated as missing across:
  - `GET`
  - `EXISTS`
  - `COUNT`
  - `KEYS`
  - `TTL`
- `SET` replaces the entire entry and clears any previous expiry
- `UPDATE` changes only the value and preserves an existing expiry
- `EXPIRE key 0` causes immediate expiration

TinyKV uses lazy expiration for point lookups and eager cleanup for full scans such as `COUNT`, `KEYS`, and `SAVE`. There is no background thread or timer subsystem.

## Persistence

TinyKV can snapshot the current in-memory state to disk and restore it later:

- `SAVE <filename>`
- `LOAD <filename>`

Persistence format:

- first line: `tinykv1`
- each subsequent line:
  - `escaped_key<TAB>escaped_value<TAB>expiry`
- expiry encoding:
  - `-1` means no expiration
  - otherwise the value is a Unix epoch timestamp in seconds

Escaping currently supports:

- backslash
- tab
- newline

Important persistence behavior:

- `SAVE` writes only live keys
- `SAVE` overwrites the target file with the current live snapshot
- `LOAD` replaces the current in-memory state instead of merging into it
- malformed files fail the load
- malformed files do not partially overwrite the current in-memory state
- expired persisted rows are skipped during load so stale keys are not restored as live entries

## Build

### Linux / macOS / WSL

```bash
cmake -S . -B build
cmake --build build
./build/tinykv
```

### Windows (MSVC)

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\tinykv.exe
```

## Running Tests

The repository includes a lightweight automated test suite for storage, TTL, persistence, and escaping behavior.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The registered CTest target is `tinykv_storage_tests`.

The tests are currently storage-centric. They exercise `Storage` directly rather than driving the REPL, and they avoid wall-clock flakiness by injecting a deterministic clock into `Storage`.

## Example Session

```text
tinykv> SET user alice
Stored

tinykv> GET user
alice

tinykv> EXPIRE user 10
1

tinykv> TTL user
10

tinykv> SAVE data.db
Saved

tinykv> CLEAR
Cleared

tinykv> LOAD data.db
Loaded

tinykv> GET user
alice
```

## Project Structure

```text
tinykv/
|-- include/
|   |-- app.hpp
|   |-- command.hpp
|   |-- parser.hpp
|   `-- storage.hpp
|-- src/
|   |-- app.cpp
|   |-- command.cpp
|   |-- main.cpp
|   |-- parser.cpp
|   `-- storage.cpp
|-- tests/
|   `-- storage_tests.cpp
`-- CMakeLists.txt
```

## Design Choices and Tradeoffs

- Simple command grammar
  - The REPL splits on whitespace only. This keeps parsing easy to reason about, but filenames and values cannot currently contain spaces as single arguments.
- Storage-centric semantics
  - Expiration and persistence logic are kept in `Storage` rather than distributed across the CLI.
- Text-based persistence
  - The on-disk format is easy to inspect and debug, but it is not optimized for large datasets or binary-safe general serialization.
- Single-process design
  - There is no networking, concurrency model, replication, or durability strategy beyond explicit save/load snapshots.
- Deterministic TTL tests
  - A small injectable clock seam was added for testability instead of using sleeps in tests.

## Limitations

Current limitations are intentional:

- single-process only
- no network server
- no concurrent access handling
- no write-ahead log or crash recovery
- no incremental persistence
- no quoted command parsing
- no support for multi-word values at the REPL level
- no parser or app-dispatch test suite yet; automated tests are currently storage-focused
- no transactions, batching, or replication
- no memory management policies beyond standard container behavior

## Why I Built This

I built TinyKV as a focused systems project to practice core C++ engineering skills in a setting that is small enough to reason about end to end.

It demonstrates:

- value ownership and move semantics
- interface and responsibility boundaries
- REPL command parsing and dispatch
- TTL and state lifecycle handling
- file I/O and explicit persistence parsing
- deterministic testing of time-dependent behavior
- CMake-based build and test workflow

For systems and performance-oriented software roles, the goal of this project is not to claim scale or production readiness. The goal is to show careful implementation, clean semantics, and a habit of making behavior explicit and testable.

## Future Improvements

Reasonable next steps for this project:

- quoted-string parsing for values and filenames with spaces
- parser and app-level tests in addition to storage tests
- split `storage.cpp` responsibilities if persistence logic grows further
- clearer command output formatting for `KEYS`
- optional append-only or journal-based persistence
- basic benchmarking and profiling for operation costs

## Status

TinyKV is currently a clean educational systems project with working CRUD operations, TTL support, persistence, and automated tests. It is best viewed as a strong implementation foundation rather than a complete database.
