#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace Viewer {

enum class TextureType { Diffuse, Specular, Emission };
using TextureID = unsigned int;
using TextureLayerIndex = int;

/// Layers of one `GL_TEXTURE_2D_ARRAY`.
///
/// `id` isn't owned: whoever created the texture deletes it. The shader averages all the layers of a type and
/// has room for 256 per type.
struct TextureData {
    TextureID id{0};
    std::unordered_map<TextureType, std::vector<TextureLayerIndex>> textures;
};

/// How a surface looks.
///
/// `color` is added on top of the lit textures, so it should be black for textured meshes. Without textures
/// the surface has this flat, unlit colour.
struct Material {
    glm::vec3 color = glm::vec3(0.0);
    std::optional<TextureData> textureData;
    float shininess = 32;
};

/// A directional light.
struct GlobalLight {
    glm::vec3 color = glm::vec3(1.0);
    /// The direction towards the light (minus the light direction), not a position.
    glm::vec3 position = glm::vec3(0.0, 0.0, 0.0);

    float ambientIntence = 0.3;
    float diffuseIntence = 0.7;
    float specularIntence = 1.0;
};

/// A light that shines in all directions from a point.
struct PointLight {
    glm::vec3 color = glm::vec3(1.0);
    /// In world space.
    glm::vec3 position = glm::vec3(0.0, 0.0, 0.0);

    /// Attenuation at distance d: 1 / (constant + linear d + quadratic d^2).
    float constant = 1.0;
    float linear = 0.09;
    float quadratic = 0.032;

    float ambientIntence = 0.3;
    float diffuseIntence = 0.7;
    float specularIntence = 1.0;
};

/// A light that shines in a cone from a point.
///
/// It has full strength inside the `cutOff` angle and fades to zero at the `outerCutOff` angle; both are
/// stored as cosines.
struct SpotLight {
    glm::vec3 color = glm::vec3(1.0);
    /// In world space.
    glm::vec3 position = glm::vec3(0.0, 0.0, 0.0);
    /// The direction the light shines in.
    glm::vec3 direction = glm::vec3(1.0, 0.0, 0.0);

    float cutOff = glm::cos(glm::radians(12.5f));
    float outerCutOff = glm::cos(glm::radians(15.0f));

    /// Attenuation as for PointLight.
    float constant = 1.0;
    float linear = 0.09;
    float quadratic = 0.032;

    float ambientIntence = 0.;
    float diffuseIntence = 1.0;
    float specularIntence = 1.0;
};

/// A linked GL shader program.
///
/// It owns the program, so it is move-only, and it must be destroyed while the GL context is alive.
class ShaderProgram {
   public:
    /// Compiles and links a program from a vertex and a fragment shader file.
    ///
    /// The sources go through prepareShaderSource() with the dialect of the platform.
    ///
    /// \return `std::nullopt` when a file is missing or empty, or a shader doesn't compile or link; the
    ///     reason is printed.
    static std::optional<ShaderProgram> createShaderProgram(const std::filesystem::path& vShaderPath,
                                                            const std::filesystem::path& sShaderPath);
    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;
    ShaderProgram(ShaderProgram&& other) noexcept;
    ShaderProgram& operator=(ShaderProgram&& other) noexcept;
    ~ShaderProgram();

    /// Makes this the current GL program.
    void use();
    /// \name Uniforms
    /// The program must be in use. A name the shader doesn't have is ignored. The struct overloads set the
    /// fields of the GLSL struct `structName`, whose names must match the C++ side exactly, the misspelled
    /// `...Intence` included.
    /// \{
    void setUniform(const std::string& varName, bool value);
    void setUniform(const std::string& varName, int value);
    void setUniform(const std::string& varName, unsigned int value);
    void setUniform(const std::string& varName, float value);
    void setUniform(const std::string& varName, const glm::mat4& transform);
    void setUniform(const std::string& varName, const glm::vec3& color);
    /// Also binds the material's texture array to texture unit 0.
    ///
    /// Without texture data the layer counts keep their last values, so call clearMaterial() after drawing.
    void setUniform(const std::string& structName, const Material& material);
    /// Unbinds the texture array and sets the layer counts to 0.
    void clearMaterial(const std::string& structName);
    void setUniform(const std::string& structName, const GlobalLight& light);
    void setUniform(const std::string& structName, const SpotLight& light);
    void setUniform(const std::string& structName, const PointLight& light);
    /// \}

   private:
    explicit ShaderProgram(unsigned int programId);
    void release_();

    unsigned int programId_{0};
};

}  // namespace Viewer
