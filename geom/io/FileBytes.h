#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <system_error>
#include <vector>

namespace Geom {

// the whole content of a regular file; a missing file, a directory or a failed read gives the error code
std::expected<std::vector<std::byte>, std::error_code> readFileBytes(const std::filesystem::path& file);

}  // namespace Geom
