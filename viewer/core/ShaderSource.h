#pragma once

#include <string>
#include <string_view>

namespace Viewer {

/// The GLSL version a shader is compiled as: desktop OpenGL 3.3 or WebGL2.
enum class ShaderDialect { Glsl330Core, GlslEs300 };

/// The `#version` line plus, for GLSL ES, the default precisions.
std::string shaderHeader(ShaderDialect dialect);

/// Makes a shader source compile in the given dialect.
///
/// The first line that is neither blank nor a `//` comment is replaced with shaderHeader() if it is a
/// `#version` directive; the lines above it stay. Otherwise the header is put in front. A `#line` directive
/// keeps the compiler's line numbers matching the file whenever the header changes the line count, so a
/// source that starts with the dialect's one-line header comes out unchanged.
std::string prepareShaderSource(std::string_view source, ShaderDialect dialect);

}  // namespace Viewer
