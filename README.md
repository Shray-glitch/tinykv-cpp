# TinyKV

[![CI](https://github.com/Shray-glitch/tinykv-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Shray-glitch/tinykv-cpp/actions/workflows/ci.yml)

TinyKV is a compact in-memory key-value store written in **C++20**. It implements CRUD operations, TTL-based expiration, snapshot persistence, command parsing, and deterministic automated tests.

The project focuses on clean storage semantics, separation of responsibilities, persistence correctness, and testable systems-oriented C++ design.

## Features

* In-memory key-value storage backed by `std::unordered_map`
* CRUD operations
* TTL-based key expiration
* Lazy expiration for point lookups
* Eager expiration cleanup for scans and persistence
* Snapshot save/load support
* Escaping for persisted keys and values
* Failure-safe loading that avoids partially replacing live state
* Deterministic TTL tests using an injectable clock
* CMake-based C++20 build
* CTest integration
* GitHub Actions CI

## Architecture

```mermaid
flowchart TD
    A[User Input] --> B[TinyKV REPL]
    B --> C[Command Parser]
    C --> D[Command]
    D --> E[Application Dispatch]
    E --> F[Storage]

    F --> G[In-Memory Key/Value Map]
    F --> H[TTL / Expiration]
    F --> I[Snapshot Persistence]
```

The code is divided into three main responsibilities:

* **Application layer** — runs the REPL, validates command arguments, and prints results
* **Parser** — converts user input into a structured `Command`
* **Storage** — owns key-value state, expiration semantics, and persistence

`Storage` is intentionally independent of the interactive shell so its behavior can be tested directly.

## Supported Commands

| Command                  | Description                                       |
| ------------------------ | ------------------------------------------------- |
| `SET <key> <value>`      | Create or replace a key                           |
| `GET <key>`              | Retrieve a value                                  |
| `DEL <key>`              | Delete a key                                      |
| `EXISTS <key>`           | Check whether a live key exists                   |
| `COUNT`                  | Return the number of live keys                    |
| `UPDATE <key> <value>`   | Update an existing value while preserving its TTL |
| `KEYS`                   | List all live keys                                |
| `CLEAR`                  | Remove all keys                                   |
| `EXPIRE <key> <seconds>` | Set a TTL on a key                                |
| `TTL <key>`              | Return the remaining TTL                          |
| `SAVE <filename>`        | Save the current live state to disk               |
| `LOAD <filename>`        | Replace the current state from a snapshot         |
| `QUIT` / `EXIT`          | Exit TinyKV                                       |

## Example

```text
tinykv> SET user alice
Stored

tinykv> GET user
alice

tinykv> EXPIRE user 10
1

tinykv> TTL user
10

tinykv> EXISTS user
1

tinykv> SAVE data.db
Saved

tinykv> CLEAR
Cleared

tinykv> LOAD data.db
Loaded

tinykv> GET user
alice
```

## TTL Semantics

Each key stores:

* its string value
* an optional absolute expiration timestamp

TinyKV uses Redis-style TTL return values:

| Result | Meaning                             |
| -----: | ----------------------------------- |
|   `-2` | Key is missing or expired           |
|   `-1` | Key exists but has no expiration    |
| `>= 0` | Remaining lifetime in whole seconds |

Expiration behavior is centralized in `Storage`.

Point operations such as `GET`, `EXISTS`, `UPDATE`, and `DEL` lazily remove an expired key when it is accessed.

Operations that inspect the full dataset, such as `COUNT`, `KEYS`, and `SAVE`, purge expired entries before operating.

`SET` replaces the complete entry and therefore clears an existing TTL.

`UPDATE` changes only the stored value and preserves the current TTL.

## Persistence

TinyKV can write the current live dataset to disk:

```text
SAVE <filename>
```

and restore it later:

```text
LOAD <filename>
```

The current persistence format is versioned using the header:

```text
tinykv1
```

Each following row contains:

```text
escaped_key<TAB>escaped_value<TAB>expiry
```

where:

* `-1` means the key has no expiration
* any other value is an absolute Unix timestamp in seconds

The persistence layer escapes:

* backslashes
* tabs
* newlines

### Load Safety

A snapshot is parsed into temporary storage first.

The active in-memory state is replaced only after the entire input has been validated successfully.

Therefore, a malformed snapshot cannot partially overwrite the existing dataset.

Persisted entries that have already expired are skipped during loading.

## Project Structure

```text
tinykv-cpp/
├── include/
│   ├── app.hpp
│   ├── command.hpp
│   ├── parser.hpp
│   └── storage.hpp
│
├── src/
│   ├── app.cpp
│   ├── command.cpp
│   ├── main.cpp
│   ├── parser.cpp
│   └── storage.cpp
│
├── tests/
│   └── storage_tests.cpp
│
├── .github/
│   └── workflows/
│       └── ci.yml
│
├── .gitignore
├── CMakeLists.txt
└── README.md
```

## Building

### Linux / WSL / macOS

```bash
cmake -S . -B build
cmake --build build
```

Run TinyKV:

```bash
./build/tinykv
```

### Windows with MSVC

```powershell
cmake -S . -B build
cmake --build build --config Release
```

Run:

```powershell
.\build\Release\tinykv.exe
```

## Testing

Configure and build the project:

```bash
cmake -S . -B build
cmake --build build
```

Run the test suite:

```bash
ctest --test-dir build --output-on-failure
```

The current automated tests focus on the `Storage` component, including:

* basic storage behavior
* TTL semantics
* immediate expiration
* expired-key visibility
* TTL preservation and replacement rules
* snapshot save/load
* malformed persistence input
* escaping behavior
* expired persisted entries

Time-dependent tests use an injectable fake clock instead of sleeps, keeping the suite deterministic and fast.

## Continuous Integration

GitHub Actions automatically configures, builds, and runs the test suite on pushes and pull requests.

The CI pipeline performs:

```text
Checkout
   ↓
CMake Configure
   ↓
Build
   ↓
CTest
```

This provides a clean-build check independent of the local development environment.

## Design Decisions

### Storage owns data semantics

TTL and persistence behavior live inside `Storage` rather than the REPL layer. Callers therefore do not need to independently reason about whether a key is expired.

### Deterministic time testing

`Storage` accepts an injectable clock provider.

Production code uses the system clock, while tests control time explicitly. This avoids slow and flaky tests based on `sleep`.

### Atomic-style load behavior

`LOAD` parses into temporary state before replacing the current dataset.

Malformed persistence data therefore leaves the existing in-memory state unchanged.

### Simple persistence format

The snapshot format is intentionally plain text and versioned. It is easy to inspect and debug, at the cost of not being optimized for large datasets.

### Explicit command dispatch

The command set is small enough that explicit dispatch remains straightforward and easy to inspect without introducing a registry or command framework.

## Current Scope and Limitations

TinyKV is deliberately a small single-process key-value store.

It currently does not implement:

* network access
* concurrent client handling
* background expiration
* transactions
* replication
* append-only logging
* crash recovery
* memory eviction policies
* incremental persistence
* quoted or multi-word REPL values
* parser or end-to-end REPL tests

These are outside the current scope rather than hidden implementation claims.

## Possible Extensions

Natural directions for extending the system include:

* socket-based client/server access
* concurrent request processing
* write-ahead logging
* parser and end-to-end tests
* benchmarking and profiling
* memory eviction policies

For the current version, the focus remains on a small, understandable implementation with well-defined storage, TTL, persistence, and testing semantics.
