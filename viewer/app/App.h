#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/Camera.h"
#include "core/MouseLook.h"
#ifndef __EMSCRIPTEN__
#include "Model.h"
#endif
#include "RenderMesh.h"
#include "ShaderProgram.h"

struct GLFWwindow;

namespace Viewer {

/// The viewer application: owns the window, the GL context, the scene and ImGui.
///
/// On the web the browser keeps calling into the object after main()'s stack frame is gone, so it must not be
/// an automatic local variable of main(); a static one is fine.
class App {
   public:
    App() = default;
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    ~App();

    /// Creates the window, the GL context, the scene and ImGui.
    ///
    /// \return False when the window, the GL context or the shaders can't be set up; the reason is printed.
    ///     Missing models and textures are only printed.
    bool init();
    /// Runs the main loop until the window is closed; does nothing unless init() succeeded.
    ///
    /// On the web the browser drives the frames and the call never returns.
    void run();
    /// Frees the GL objects, ImGui and the window. Safe to call more than once; also run by the destructor.
    void shutdown();

    /// \name Events forwarded from the GLFW callbacks
    /// \{
    void onFramebufferSize(int width, int height);
    void onKey(int key, int action);
    void onMouseMove(double xPos, double yPos);
    void onScroll(double yOffset);
    /// \}

    /// Switches interactive mode, which frees the cursor for ImGui; otherwise the mouse looks around.
    ///
    /// The next mouse event after the switch doesn't turn the camera.
    void setInteractiveMode(bool interactive);

   private:
    GLFWwindow* window_{nullptr};
    bool glfwInitialized_{false};
    bool imGuiInitialized_{false};
    std::filesystem::path assetRoot_;
    // ImGui keeps only a pointer to this string
    std::string imGuiIniPath_;

    Camera camera_;
    MouseLook mouseLook_;
    double lastFrameTime_{0.0};
    int framebufferWidth_{0};
    int framebufferHeight_{0};
    bool interactiveMode_{false};

    bool globalLightOn_{true};
    bool pointLightOn_{true};
    bool spotLightOn_{true};
    GlobalLight globalLight_;
    std::vector<PointLight> pointLights_;
    SpotLight spotLight_;

    TextureID containerTextureId_{0};
    Material containerMaterial_;
    Material lightSourceMaterial_;
    std::optional<ShaderProgram> shaderProgram_;
    std::unique_ptr<RenderMesh> cubeMesh_;
#ifndef __EMSCRIPTEN__
    std::optional<Model> backpackModel_;
    std::optional<Model> spiderModel_;
#endif

    bool initWindow_();
    bool initScene_();
    void destroyScene_();
    void initImGui_();
    void drawImGui_();
    void shutdownImGui_();
    void applyCursorMode_();
    void frame_();
    void processInput_();
    void drawScene_();
};

}  // namespace Viewer
