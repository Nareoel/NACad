#pragma once

#include <filesystem>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "RenderMesh.h"

namespace Viewer {

/// A model file loaded with assimp.
///
/// It owns its meshes and the one texture array they share, so it is move-only. It must be destroyed while
/// the GL context is alive.
class Model {
   public:
    /// Loads the file, see loadModel().
    explicit Model(const std::filesystem::path& filePath);
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    Model(Model&& other) noexcept;
    Model& operator=(Model&& other) noexcept;
    ~Model();

    /// Replaces the content with the meshes of the file, triangulated and with flipped texture coordinates.
    ///
    /// When the file can't be read, an error naming the file is printed and the model is left empty. A mesh
    /// for which no texture could be loaded gets a default colour.
    ///
    /// \pre Every mesh in the file has normals; they aren't generated.
    void loadModel(const std::filesystem::path& filePath);
    void draw(ShaderProgram& shader) const;
    /// Sets the model transform of every mesh.
    void setModelTr(const glm::mat4& tr);

    using ImagesInfo = std::vector<std::pair<TextureType, std::filesystem::path>>;

   private:
    std::filesystem::path directory_;
    std::unordered_map<std::unique_ptr<RenderMesh>, ImagesInfo> meshesAndImagesInfo_;
    TextureID textureId_{0};

    void processNode_(aiNode* node, const aiScene* scene);
    void loadFromAiMesh_(aiMesh* mesh, const aiScene* scene);
    void createTexturesAndSetMaterial_();
    void release_();
};

}  // namespace Viewer
