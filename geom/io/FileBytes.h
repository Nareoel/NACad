#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <system_error>
#include <vector>

namespace Geom {

/// Reads the whole content of a regular file.
///
/// \return The bytes, or an error code: the file system's for a missing file or a directory,
///     `std::errc::io_error` when the file can't be opened or read completely, `std::errc::file_too_large`
///     when its size doesn't fit `std::size_t`.
std::expected<std::vector<std::byte>, std::error_code> readFileBytes(const std::filesystem::path& file);

}  // namespace Geom
