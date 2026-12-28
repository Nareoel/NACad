#pragma once

#include <filesystem>
#include <functional>

namespace Viewer {

/// Picks the folder that holds the assets.
///
/// \param executable The path of the executable; may be empty when it is unknown.
/// \param hasAssets Whether a folder holds the assets; passed in so tests don't touch the disk.
/// \return The first of `<exe dir>/..`, `<exe dir>` and `currentDir` for which `hasAssets` is true, or
///     `currentDir` if there is none.
std::filesystem::path findAssetRoot(const std::filesystem::path& executable,
                                    const std::filesystem::path& currentDir,
                                    const std::function<bool(const std::filesystem::path&)>& hasAssets);

}  // namespace Viewer
