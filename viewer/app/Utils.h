#pragma once

#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "ShaderProgram.h"

namespace Viewer::Utils {

/// A texture array id and the layer of each image in it.
using TextureInfo = std::pair<TextureID, std::unordered_map<std::filesystem::path, TextureLayerIndex>>;

/// Loads the images into one mipmapped `GL_TEXTURE_2D_ARRAY`, one layer per image; the caller owns the
/// texture.
///
/// All images are flipped vertically and scaled to the largest width and height. They also get the largest
/// channel count, with missing channels set to 255. An image that can't be loaded is printed and left out.
///
/// \return Id 0 and no layers when there are no images or none could be loaded.
TextureInfo createTextureFromImages(const std::unordered_set<std::filesystem::path>& uniqueImages);

}  // namespace Viewer::Utils
