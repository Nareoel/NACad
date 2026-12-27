#include "geom/io/FileBytes.h"

#include <cstdint>
#include <fstream>
#include <limits>

namespace Geom {

std::expected<std::vector<std::byte>, std::error_code> readFileBytes(const std::filesystem::path& file) {
    std::error_code error;
    // fails for anything but a regular file, a directory included
    const std::uintmax_t size = std::filesystem::file_size(file, error);
    if (error) {
        return std::unexpected(error);
    }
    if (size > std::numeric_limits<std::size_t>::max()) {
        return std::unexpected(std::make_error_code(std::errc::file_too_large));
    }
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return std::unexpected(std::make_error_code(std::errc::io_error));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    // char may alias any object
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (static_cast<std::uintmax_t>(stream.gcount()) != size) {
        return std::unexpected(std::make_error_code(std::errc::io_error));
    }
    return bytes;
}

}  // namespace Geom
