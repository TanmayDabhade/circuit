#include "engine/core/fixed_step_scheduler.h"
#include "engine/core/key_value_file.h"
#include "engine/core/resource_store.h"
#include "engine/core/sha256.h"

#include <catch_amalgamated.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using namespace circuit::core;
using namespace std::chrono_literals;

namespace {

std::span<const std::uint8_t> bytes_of(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

int steps_over(std::chrono::nanoseconds frame, int frames) {
    FixedStepScheduler scheduler(60);
    int steps = 0;
    for (int i = 0; i < frames; ++i) {
        steps += scheduler.advance(frame).steps;
    }
    return steps;
}

/// A resource folder with one file, deleted afterwards.
class TemporaryResources {
public:
    explicit TemporaryResources(std::string_view name)
        : root_(std::filesystem::temp_directory_path() / std::format("circuit_test_{}", name)) {
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_ / "assets");
        write("assets/a file.txt", "abc");
        write("manifest.txt", std::format("{} 3 assets/a file.txt\n", sha256_hex(bytes_of("abc"))));
    }
    TemporaryResources(const TemporaryResources&) = delete;
    TemporaryResources& operator=(const TemporaryResources&) = delete;
    ~TemporaryResources() {
        std::error_code ignored;
        std::filesystem::remove_all(root_, ignored);
    }
    void write(std::string_view relative, std::string_view text) const {
        std::ofstream(root_ / relative, std::ios::binary) << text;
    }
    const std::filesystem::path& root() const { return root_; }

private:
    std::filesystem::path root_;
};

} // namespace

TEST_CASE("Step count depends on elapsed time, not on how frames divide it", "[core][scheduler]") {
    CHECK(steps_over(20ms, 500) == 600);
    CHECK(steps_over(10ms, 1000) == 600);
    CHECK(steps_over(4ms, 2500) == 600);
    CHECK(steps_over(100ms, 100) == 600);
}

TEST_CASE("Interpolation is the fraction of the next step", "[core][scheduler]") {
    FixedStepScheduler scheduler(100);
    const auto frame = scheduler.advance(25ms);
    CHECK(frame.steps == 2);
    CHECK(frame.interpolation == Catch::Approx(0.5));
    CHECK(frame.dropped == 0ns);
}

TEST_CASE("A stall is bounded and the lost time is reported", "[core][scheduler]") {
    FixedStepScheduler scheduler(100, 8);
    const auto frame = scheduler.advance(500ms);
    CHECK(frame.steps == 8);
    CHECK(frame.dropped == 420ms);
    CHECK(scheduler.advance(10ms).steps == 1);
}

TEST_CASE("Time running backwards is ignored", "[core][scheduler]") {
    FixedStepScheduler scheduler(60);
    CHECK(scheduler.advance(-5s).steps == 0);
    CHECK_THROWS(FixedStepScheduler(0));
}

TEST_CASE("Key-value files parse values and comments", "[core][config]") {
    const auto file =
        KeyValueFile::parse("# heading\r\n a.b = 1.5 # note\r\nflag=true\nv = 1 -2 3e2\n", "test");
    REQUIRE(file);
    CHECK(file.value().number("a.b").value() == 1.5);
    CHECK(file.value().boolean("flag").value());
    CHECK(file.value().numbers("v", 3).value() == std::vector<double>{1.0, -2.0, 300.0});
}

TEST_CASE("Key-value errors name the file and the key", "[core][config]") {
    CHECK_THAT(KeyValueFile::parse("a = 1\nnonsense\n", "x.cfg").error().message,
               Catch::Matchers::ContainsSubstring("x.cfg:2"));
    CHECK_THAT(KeyValueFile::parse("a = 1\na = 2\n", "x.cfg").error().message,
               Catch::Matchers::ContainsSubstring("duplicate key 'a'"));
    const auto file = KeyValueFile::parse("a = 1x\nb = nan\nc = 1 2\n", "x.cfg");
    REQUIRE(file);
    CHECK_FALSE(file.value().number("a"));
    CHECK_FALSE(file.value().number("b"));
    CHECK_FALSE(file.value().numbers("c", 3));
    CHECK_THAT(file.value().number("missing").error().message,
               Catch::Matchers::ContainsSubstring("'missing' is missing"));
}

TEST_CASE("SHA-256 matches the FIPS 180-4 examples", "[core][resources]") {
    CHECK(sha256_hex({}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256_hex(bytes_of("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    // 56 bytes: the length no longer fits in the first padded block.
    CHECK(sha256_hex(bytes_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST_CASE("Intact resources open", "[core][resources]") {
    const TemporaryResources resources("intact");
    const auto store = ResourceStore::open(resources.root());
    REQUIRE(store);
    CHECK(store.value().file_count() == 1);
}

TEST_CASE("A manifest with Windows line endings is read like any other", "[core][resources]") {
    const TemporaryResources resources("crlf");
    resources.write("manifest.txt", std::format("{} 3 assets/a file.txt\r\n", sha256_hex(bytes_of("abc"))));
    const auto store = ResourceStore::open(resources.root());
    REQUIRE(store);
    CHECK(store.value().file_count() == 1);
}

TEST_CASE("Damaged and missing resources are reported by name", "[core][resources]") {
    const TemporaryResources resources("damaged");
    resources.write("assets/a file.txt", "abd"); // Same size, different content.
    CHECK_THAT(ResourceStore::open(resources.root()).error().message,
               Catch::Matchers::ContainsSubstring("damaged: assets/a file.txt"));
    std::filesystem::remove(resources.root() / "assets/a file.txt");
    CHECK_THAT(ResourceStore::open(resources.root()).error().message,
               Catch::Matchers::ContainsSubstring("missing: assets/a file.txt"));
    std::filesystem::remove(resources.root() / "manifest.txt");
    CHECK_FALSE(ResourceStore::open(resources.root()));
}
