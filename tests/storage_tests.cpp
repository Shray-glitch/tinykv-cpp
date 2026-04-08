// storage_tests exercises Storage directly with a tiny custom test harness.
// The suite focuses on TTL, persistence, and escaping semantics rather than REPL parsing.
#include "storage.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace std::chrono_literals;

// FakeClock gives tests precise control over "now" without sleeping.
// Tests advance time explicitly so TTL checks stay deterministic and fast.
class FakeClock {
public:
    explicit FakeClock(Storage::Clock::time_point start) : now_(start) {}

    Storage::Clock::time_point now() const {
        return now_;
    }

    void advance(std::chrono::seconds delta) {
        now_ += delta;
    }

private:
    Storage::Clock::time_point now_;
};

// TempFile allocates and cleans up a file path for persistence tests.
// Test cases can write real files without leaving artifacts behind.
class TempFile {
public:
    TempFile() : path_(std::filesystem::temp_directory_path() / unique_name()) {}

    ~TempFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    const std::filesystem::path& path() const {
        return path_;
    }

private:
    static std::string unique_name() {
        static std::size_t counter = 0;
        ++counter;
        return "tinykv_test_" + std::to_string(counter) + ".db";
    }

    std::filesystem::path path_;
};

// write_file creates small malformed or hand-authored fixtures directly from tests.
void write_file(const std::filesystem::path& path, std::string_view content) {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("failed to create test file");
    }

    out << content;
}

// contains keeps KEYS assertions readable without pulling in a larger framework.
bool contains(const std::vector<std::string>& items, std::string_view target) {
    for (const auto& item : items) {
        if (item == target) {
            return true;
        }
    }

    return false;
}

// require is the minimal assertion primitive for this standalone test binary.
// Throwing exceptions keeps each test body compact and lets the runner report failures cleanly.
void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void require_value(const std::string* actual, std::string_view expected) {
    require(actual != nullptr, "expected a value but got nullptr");
    require(*actual == expected, "unexpected stored value");
}

// make_storage injects the fake clock while keeping test bodies compact.
Storage make_storage(FakeClock& clock) {
    return Storage([&clock]() { return clock.now(); });
}

void test_set_then_get_returns_value() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("name", "shray");
    require_value(storage.get("name"), "shray");
}

void test_set_clears_old_expiry() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v1");
    require(storage.expire("k", 5), "expire should succeed");
    storage.set("k", "v2");
    clock.advance(10s);

    require_value(storage.get("k"), "v2");
    require(storage.ttl("k") == -1, "SET should clear expiry");
}

void test_update_preserves_expiry() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v1");
    require(storage.expire("k", 10), "expire should succeed");
    require(storage.update("k", "v2"), "update should succeed");

    require_value(storage.get("k"), "v2");
    require(storage.ttl("k") == 10, "UPDATE should preserve expiry");
}

void test_expire_on_missing_key_returns_false() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    require(!storage.expire("missing", 5), "expire should fail for missing key");
}

void test_ttl_on_missing_key_returns_minus_two() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    require(storage.ttl("missing") == -2, "TTL should return -2 for missing keys");
}

void test_ttl_on_non_expiring_key_returns_minus_one() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v");
    require(storage.ttl("k") == -1, "TTL should return -1 without expiry");
}

void test_expire_zero_causes_immediate_expiration() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v");
    require(storage.expire("k", 0), "expire should succeed");
    require(storage.ttl("k") == -2, "TTL should report immediate expiration");
    require(storage.get("k") == nullptr, "key should be gone after EXPIRE 0");
}

void test_expired_keys_behave_as_missing_for_get() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v");
    require(storage.expire("k", 5), "expire should succeed");
    clock.advance(5s);

    require(storage.get("k") == nullptr, "expired key should be missing for GET");
}

void test_expired_keys_behave_as_missing_for_exists() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v");
    require(storage.expire("k", 5), "expire should succeed");
    clock.advance(5s);

    require(!storage.exists("k"), "expired key should be missing for EXISTS");
}

void test_expired_keys_are_excluded_from_count() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("live", "1");
    storage.set("dead", "2");
    require(storage.expire("dead", 5), "expire should succeed");
    clock.advance(5s);

    require(storage.count() == 1, "COUNT should exclude expired keys");
}

void test_expired_keys_are_excluded_from_keys() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("live", "1");
    storage.set("dead", "2");
    require(storage.expire("dead", 5), "expire should succeed");
    clock.advance(5s);

    const auto keys = storage.keys();
    require(keys.size() == 1, "KEYS should exclude expired keys");
    require(contains(keys, "live"), "KEYS should keep live keys");
    require(!contains(keys, "dead"), "KEYS should remove expired keys");
}

void test_ttl_on_expired_key_returns_minus_two() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    storage.set("k", "v");
    require(storage.expire("k", 5), "expire should succeed");
    clock.advance(5s);

    require(storage.ttl("k") == -2, "TTL should return -2 for expired keys");
}

void test_save_then_load_restores_multiple_keys() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("a", "1");
    source.set("b", "2");
    require(source.save(file.path().string()), "save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("a"), "1");
    require_value(loaded.get("b"), "2");
}

void test_load_restores_normal_non_expiring_entries() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    TempFile file;
    write_file(file.path(), "tinykv1\nname\tvalue\t-1\n");

    Storage storage = make_storage(clock);
    require(storage.load(file.path().string()), "load should succeed");
    require_value(storage.get("name"), "value");
    require(storage.ttl("name") == -1, "loaded non-expiring entry should keep TTL -1");
}

void test_save_overwrite_keeps_latest_value() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("k", "old");
    require(source.save(file.path().string()), "initial save should succeed");
    source.set("k", "new");
    require(source.save(file.path().string()), "overwrite save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("k"), "new");
}

void test_save_writes_only_live_keys() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("live", "1");
    source.set("dead", "2");
    require(source.expire("dead", 5), "expire should succeed");
    clock.advance(5s);
    require(source.save(file.path().string()), "save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("live"), "1");
    require(loaded.get("dead") == nullptr, "expired key should not be saved");
}

void test_load_restores_future_expiring_entries_correctly() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("k", "v");
    require(source.expire("k", 10), "expire should succeed");
    require(source.save(file.path().string()), "save should succeed");

    FakeClock load_clock(Storage::Clock::time_point(1005s));
    Storage loaded = make_storage(load_clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("k"), "v");
    require(loaded.ttl("k") == 5, "loaded entry should keep remaining TTL");
}

void test_load_skips_already_expired_entries() {
    FakeClock save_clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(save_clock);
    TempFile file;

    source.set("k", "v");
    require(source.expire("k", 5), "expire should succeed");
    require(source.save(file.path().string()), "save should succeed");

    FakeClock load_clock(Storage::Clock::time_point(1005s));
    Storage loaded = make_storage(load_clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require(loaded.get("k") == nullptr, "expired entries should not be restored");
}

void test_load_replaces_in_memory_state_instead_of_merging() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);
    TempFile file;

    storage.set("keep", "old");
    write_file(file.path(), "tinykv1\nfresh\tvalue\t-1\n");

    require(storage.load(file.path().string()), "load should succeed");
    require(storage.get("keep") == nullptr, "LOAD should replace old state");
    require_value(storage.get("fresh"), "value");
}

void test_missing_file_causes_load_failure_gracefully() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);

    require(!storage.load("tinykv_missing_file_should_not_exist.db"),
        "load should fail for missing files");
}

void test_malformed_header_causes_load_failure() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);
    TempFile file;

    write_file(file.path(), "not_tinykv1\nkey\tvalue\t-1\n");
    require(!storage.load(file.path().string()), "load should fail on malformed header");
}

void test_malformed_line_does_not_partially_overwrite_state() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage storage = make_storage(clock);
    TempFile file;

    storage.set("keep", "value");
    write_file(file.path(), "tinykv1\nbroken_line\n");

    require(!storage.load(file.path().string()), "load should fail on malformed line");
    require_value(storage.get("keep"), "value");
}

void test_backslash_round_trip_through_save_and_load() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("path", R"(C:\tinykv\data)");
    require(source.save(file.path().string()), "save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("path"), R"(C:\tinykv\data)");
}

void test_tab_round_trip_through_save_and_load() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("tabbed", "left\tright");
    require(source.save(file.path().string()), "save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("tabbed"), "left\tright");
}

void test_newline_round_trip_through_save_and_load() {
    FakeClock clock(Storage::Clock::time_point(1000s));
    Storage source = make_storage(clock);
    TempFile file;

    source.set("multiline", "line1\nline2");
    require(source.save(file.path().string()), "save should succeed");

    Storage loaded = make_storage(clock);
    require(loaded.load(file.path().string()), "load should succeed");
    require_value(loaded.get("multiline"), "line1\nline2");
}

struct TestCase {
    const char* name;
    void (*run)();
};

// run_all_tests executes the suite and returns a process exit code for CTest.
int run_all_tests(const std::initializer_list<TestCase>& tests) {
    int failures = 0;

    for (const auto& test : tests) {
        try {
            test.run();
            std::cout << "[PASS] " << test.name << "\n";
        } catch (const std::exception& error) {
            ++failures;
            std::cout << "[FAIL] " << test.name << ": " << error.what() << "\n";
        }
    }

    return failures;
}
} // namespace

int main() {
    const int failures = run_all_tests({
        {"SET then GET returns stored value", test_set_then_get_returns_value},
        {"SET clears old expiry", test_set_clears_old_expiry},
        {"UPDATE preserves expiry", test_update_preserves_expiry},
        {"EXPIRE on missing key returns false", test_expire_on_missing_key_returns_false},
        {"TTL on missing key returns -2", test_ttl_on_missing_key_returns_minus_two},
        {"TTL on non-expiring key returns -1", test_ttl_on_non_expiring_key_returns_minus_one},
        {"EXPIRE key 0 causes immediate expiration", test_expire_zero_causes_immediate_expiration},
        {"Expired keys behave as missing for GET", test_expired_keys_behave_as_missing_for_get},
        {"Expired keys behave as missing for EXISTS", test_expired_keys_behave_as_missing_for_exists},
        {"Expired keys are excluded from COUNT", test_expired_keys_are_excluded_from_count},
        {"Expired keys are excluded from KEYS", test_expired_keys_are_excluded_from_keys},
        {"TTL on expired key returns -2", test_ttl_on_expired_key_returns_minus_two},
        {"SAVE then LOAD restores multiple keys", test_save_then_load_restores_multiple_keys},
        {"LOAD restores normal non-expiring entries", test_load_restores_normal_non_expiring_entries},
        {"SAVE overwrite keeps latest value", test_save_overwrite_keeps_latest_value},
        {"SAVE writes only live keys", test_save_writes_only_live_keys},
        {"LOAD restores future-expiring entries correctly", test_load_restores_future_expiring_entries_correctly},
        {"LOAD skips already expired entries", test_load_skips_already_expired_entries},
        {"LOAD replaces current state instead of merging", test_load_replaces_in_memory_state_instead_of_merging},
        {"Missing file causes load failure gracefully", test_missing_file_causes_load_failure_gracefully},
        {"Malformed header causes load failure", test_malformed_header_causes_load_failure},
        {"Malformed line does not partially overwrite state", test_malformed_line_does_not_partially_overwrite_state},
        {"Backslash round-trip through SAVE and LOAD", test_backslash_round_trip_through_save_and_load},
        {"Tab round-trip through SAVE and LOAD", test_tab_round_trip_through_save_and_load},
        {"Newline round-trip through SAVE and LOAD", test_newline_round_trip_through_save_and_load},
    });

    return failures == 0 ? 0 : 1;
}
