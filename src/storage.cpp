// storage.cpp implements the in-memory key/value store, TTL semantics,
// and a simple line-based persistence format.
// It keeps expiration policy local so callers do not need to reason about stale data.
#include "storage.hpp"

#include <fstream>
#include <string_view>
#include <utility>

// Production storage uses the real system clock.
Storage::Storage() : Storage(Clock::now) {}

// Tests can inject a fake clock to make TTL behavior deterministic.
Storage::Storage(NowProvider now_provider) : now_provider_(std::move(now_provider)) {}

bool Storage::set(std::string key, std::string value) {
    // SET replaces the full entry, including clearing any previous expiry.
    // This gives SET "replace" semantics instead of preserving old TTL metadata.
    data_[std::move(key)] = Entry{std::move(value), std::nullopt};
    return true;
}

const std::string* Storage::get(const std::string& key) {
    const auto it = find_live(key);
    if (it == data_.end()) {
        return nullptr;
    }

    return &it->second.value;
}

bool Storage::del(const std::string& key) {
    const auto it = find_live(key);
    if (it == data_.end()) {
        return false;
    }

    data_.erase(it);
    return true;
}

bool Storage::exists(const std::string& key) {
    // EXISTS shares the same live-key lookup path as GET/UPDATE/DEL.
    return find_live(key) != data_.end();
}

std::size_t Storage::count() {
    // COUNT is defined over live entries only.
    purge_expired();
    return data_.size();
}

bool Storage::update(const std::string& key, std::string value) {
    auto it = find_live(key);
    if (it == data_.end()) {
        return false;
    }

    // UPDATE preserves the existing expiry and only replaces the value payload.
    it->second.value = std::move(value);
    return true;
}

std::vector<std::string> Storage::keys() {
    // KEYS also reports only live entries, so it performs eager cleanup first.
    purge_expired();

    std::vector<std::string> result;
    for (const auto& pair : data_) {
        result.push_back(pair.first);
    }

    return result;
}

void Storage::clear() {
    data_.clear();
}

bool Storage::expire(const std::string& key, std::size_t seconds) {
    auto it = find_live(key);
    if (it == data_.end()) {
        return false;
    }

    // Expiry is stored as an absolute timestamp so it can be persisted across restarts.
    // EXPIRE 0 therefore maps to immediate expiration at the current time.
    it->second.expires_at = now() + std::chrono::seconds(seconds);
    return true;
}

int Storage::ttl(const std::string& key) {
    auto it = find_live(key);
    if (it == data_.end()) {
        return -2;
    }

    if (!it->second.expires_at.has_value()) {
        return -1;
    }

    // TTL follows Redis-style return values:
    // -2 missing/expired, -1 no expiry, otherwise remaining whole seconds.
    // The value is truncated to whole seconds because the user-facing command works in seconds.
    const auto remaining = std::chrono::duration_cast<std::chrono::seconds>(
        *it->second.expires_at - now());

    if (remaining <= std::chrono::seconds(0)) {
        data_.erase(it);
        return -2;
    }

    return static_cast<int>(remaining.count());
}

bool Storage::is_expired(const Entry& entry) const {
    // Expired entries are treated as missing everywhere in storage.
    return entry.expires_at.has_value() && now() >= *entry.expires_at;
}

Storage::Map::iterator Storage::find_live(const std::string& key) {
    auto it = data_.find(key);
    if (it == data_.end()) {
        return it;
    }

    // Lazy expiration keeps cleanup local to normal storage operations. This means
    // expired keys are removed when touched, rather than by a background thread.
    if (is_expired(it->second)) {
        data_.erase(it);
        return data_.end();
    }

    return it;
}

void Storage::purge_expired() {
    for (auto it = data_.begin(); it != data_.end();) {
        if (is_expired(it->second)) {
            it = data_.erase(it);
        } else {
            ++it;
        }
    }
}

Storage::Clock::time_point Storage::now() const {
    return now_provider_();
}

bool Storage::save(const std::string& filename) {
    // Persist only live state; dead keys should not be resurrected by a later LOAD.
    // SAVE overwrites the target file with the current snapshot of storage.
    purge_expired();

    std::ofstream out(filename);
    if (!out) {
        return false;
    }

    out << "tinykv1\n";
    // Each row is escaped_key<TAB>escaped_value<TAB>expiry_epoch_or_-1.
    // The "tinykv1" header allows the format to evolve without silent misreads.
    for (const auto& [key, entry] : data_) {
        out << escape_field(key) << '\t'
            << escape_field(entry.value) << '\t'
            << serialize_expiry(entry) << '\n';
    }

    return static_cast<bool>(out);
}

bool Storage::load(const std::string& filename) {
    std::ifstream in(filename);
    if (!in) {
        return false;
    }

    std::string header;
    if (!std::getline(in, header) || header != "tinykv1") {
        return false;
    }

    // Parse into a temporary map so malformed input cannot partially overwrite live state.
    // LOAD replaces the current dataset rather than merging into it.
    Map loaded_data;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) {
            continue;
        }

        std::string key;
        Entry entry;
        if (!parse_entry_line(line, key, entry)) {
            return false;
        }

        // Stale persisted rows are skipped so already-expired keys do not come back to life.
        if (is_expired(entry)) {
            continue;
        }

        loaded_data[std::move(key)] = std::move(entry);
    }

    if (!in.eof() && in.fail()) {
        return false;
    }

    data_ = std::move(loaded_data);
    return true;
}

std::string Storage::escape_field(const std::string& field) const {
    std::string escaped;
    for (const char ch : field) {
        // Keep the file format line-oriented by escaping separators and control characters.
        // This is enough for the current plain-text persistence format without introducing JSON.
        if (ch == '\\') {
            escaped += "\\\\";
        } else if (ch == '\t') {
            escaped += "\\t";
        } else if (ch == '\n') {
            escaped += "\\n";
        } else {
            escaped += ch;
        }
    }

    return escaped;
}

std::optional<std::string> Storage::unescape_field(const std::string& field) const {
    std::string value;
    for (std::size_t i = 0; i < field.size(); ++i) {
        const char ch = field[i];
        if (ch != '\\') {
            value += ch;
            continue;
        }

        if (i + 1 >= field.size()) {
            return std::nullopt;
        }

        // Unknown escapes mark the persisted row as malformed.
        // Failing hard here is safer than silently accepting corrupted persistence data.
        const char next = field[i + 1];
        if (next == '\\') {
            value += '\\';
        } else if (next == 't') {
            value += '\t';
        } else if (next == 'n') {
            value += '\n';
        } else {
            return std::nullopt;
        }

        ++i;
    }

    return value;
}

std::string Storage::serialize_expiry(const Entry& entry) const {
    if (!entry.expires_at.has_value()) {
        return "-1";
    }

    const auto epoch_seconds = std::chrono::duration_cast<std::chrono::seconds>(
        entry.expires_at->time_since_epoch()).count();
    return std::to_string(epoch_seconds);
}

bool Storage::parse_entry_line(const std::string& line, std::string& key, Entry& entry) const {
    const std::string_view line_view(line);
    // The format is exactly three columns separated by tabs.
    // Escaping happens inside each field, so raw tabs only belong to the column boundaries.
    const std::size_t first_tab = line_view.find('\t');
    if (first_tab == std::string_view::npos) {
        return false;
    }

    const std::size_t second_tab = line_view.find('\t', first_tab + 1);
    if (second_tab == std::string_view::npos) {
        return false;
    }

    if (line_view.find('\t', second_tab + 1) != std::string_view::npos) {
        return false;
    }

    const auto key_text = unescape_field(std::string(line_view.substr(0, first_tab)));
    const auto value_text = unescape_field(
        std::string(line_view.substr(first_tab + 1, second_tab - first_tab - 1)));
    if (!key_text.has_value() || !value_text.has_value()) {
        return false;
    }

    long long epoch_seconds = 0;
    try {
        std::size_t consumed = 0;
        // Reject trailing junk in the expiry column for strict file parsing.
        epoch_seconds = std::stoll(std::string(line_view.substr(second_tab + 1)), &consumed);
        if (consumed != line_view.size() - second_tab - 1) {
            return false;
        }
    } catch (...) {
        return false;
    }

    key = std::move(*key_text);
    entry.value = std::move(*value_text);

    if (epoch_seconds == -1) {
        entry.expires_at = std::nullopt;
        return true;
    }

    // Values below -1 are invalid in the current format.
    if (epoch_seconds < -1) {
        return false;
    }

    entry.expires_at = Clock::time_point(std::chrono::seconds(epoch_seconds));
    return true;
}
