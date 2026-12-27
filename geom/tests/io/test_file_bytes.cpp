#include "geom/io/FileBytes.h"

#include <doctest/doctest.h>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

// removes the file or empty directory when the test ends, also when a REQUIRE fails on the way
class RemoveAtEnd {
   public:
    explicit RemoveAtEnd(fs::path path) : path_(std::move(path)) {}
    RemoveAtEnd(const RemoveAtEnd&) = delete;
    RemoveAtEnd& operator=(const RemoveAtEnd&) = delete;
    ~RemoveAtEnd() {
        std::error_code error;
        fs::remove(path_, error);
    }

   private:
    fs::path path_;
};

// writes into the current directory (the build dir, or Node's in-memory file system under Emscripten)
void sWriteFile(const fs::path& file, const std::string& content) {
    std::ofstream stream(file, std::ios::binary);
    REQUIRE(stream.good());
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    REQUIRE(stream.good());
}

}  // namespace

TEST_CASE("readFileBytes reads a file byte for byte") {
    const fs::path file = "nacad_test_read_file_bytes.bin";
    const RemoveAtEnd cleanup(file);
    const std::string content("solid\0\xFF\r\n\x80 end", 14);
    sWriteFile(file, content);
    const auto bytes = Geom::readFileBytes(file);
    REQUIRE(bytes.has_value());
    REQUIRE(bytes->size() == content.size());
    for (std::size_t i = 0; i < content.size(); ++i) {
        CAPTURE(i);
        CHECK((*bytes)[i] == static_cast<std::byte>(content[i]));
    }
}

TEST_CASE("readFileBytes reads an empty file as no bytes") {
    const fs::path file = "nacad_test_read_file_bytes_empty.bin";
    const RemoveAtEnd cleanup(file);
    sWriteFile(file, "");
    const auto bytes = Geom::readFileBytes(file);
    REQUIRE(bytes.has_value());
    CHECK(bytes->empty());
}

TEST_CASE("readFileBytes gives an error for a missing file and a directory") {
    const auto missing = Geom::readFileBytes("nacad_test_no_such_file.bin");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error());

    const fs::path directory = "nacad_test_read_file_bytes_dir";
    const RemoveAtEnd cleanup(directory);
    std::error_code error;
    fs::create_directory(directory, error);
    REQUIRE_FALSE(error);
    const auto fromDirectory = Geom::readFileBytes(directory);
    REQUIRE_FALSE(fromDirectory.has_value());
    CHECK(fromDirectory.error());
}
