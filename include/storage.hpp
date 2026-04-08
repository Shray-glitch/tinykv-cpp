// Storage owns the in-memory key/value state, TTL handling, and
// the current text-based persistence format.
// It is the only layer that knows how expiration and persistence interact.
#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class Storage {
public:
    using Clock = std::chrono::system_clock;
    // NowProvider is overridable for deterministic tests; production uses Clock::now.
    // This keeps time-based behavior testable without sleeps or background timers.
    using NowProvider = std::function<Clock::time_point()>;

    // Entry is the persisted unit of storage: value plus optional absolute expiry.
    // Expiry is stored as an absolute system-clock timestamp so it survives SAVE/LOAD.
    struct Entry {
        std::string value;
        std::optional<Clock::time_point> expires_at;
    };

    Storage();
    explicit Storage(NowProvider now_provider);

    bool set(std::string key, std::string value);
    const std::string* get(const std::string& key);
    bool del(const std::string& key);
    bool exists(const std::string& key);
    std::size_t count();
    bool update(const std::string& key, std::string value);
    std::vector<std::string> keys();
    void clear();
    bool expire(const std::string& key, std::size_t seconds);
    int ttl(const std::string& key);
    bool save(const std::string& filename);
    bool load(const std::string& filename);


private:
    using Map = std::unordered_map<std::string, Entry>;

    // Expired entries are treated as missing by all read/write operations.
    // The helper does not erase by itself; callers decide whether to purge lazily or eagerly.
    bool is_expired(const Entry& entry) const;
    // Returns a live iterator or data_.end(); expired entries are erased lazily here.
    // This centralizes the "expired means missing" rule in one place.
    Map::iterator find_live(const std::string& key);
    // Purges expired entries before full scans such as COUNT, KEYS, and SAVE.
    // Full scans need eager cleanup so expired keys do not leak into results.
    void purge_expired();
    // Centralized clock access keeps TTL logic and tests consistent.
    Clock::time_point now() const;
    // Escapes fields for the line-based save format.
    // Tabs, newlines, and backslashes are encoded so a row always stays on one line.
    std::string escape_field(const std::string& field) const;
    // Reverses escape_field; returns std::nullopt for malformed escape sequences.
    std::optional<std::string> unescape_field(const std::string& field) const;
    // Serializes expiry as -1 or Unix epoch seconds.
    // "-1" means no expiry; any other value is interpreted as an absolute timestamp.
    std::string serialize_expiry(const Entry& entry) const;
    // Parses a single persisted row into a key and Entry.
    // The current on-disk format is: escaped_key<TAB>escaped_value<TAB>expiry.
    bool parse_entry_line(const std::string& line, std::string& key, Entry& entry) const;

    Map data_;
    NowProvider now_provider_;
};
