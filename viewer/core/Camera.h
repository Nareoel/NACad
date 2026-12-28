#pragma once

#include <glm/glm.hpp>

namespace Viewer {

/// A first-person camera with yaw and pitch; all angles are in degrees.
class Camera {
   public:
    enum class MovementType { Forward, Backward, Left, Right, Up, Down };
    Camera();

    /// The vertical field of view.
    float fieldOfView() const;
    double yaw() const;
    double pitch() const;
    glm::mat4 viewMatrix() const;
    const glm::vec3& position() const;
    const glm::vec3& front() const;
    const glm::vec3& up() const;
    /// Moves the camera along its own axes at 2.5 units per second.
    ///
    /// \param deltaTime In seconds.
    void processKeyboard(MovementType movement, double deltaTime);
    /// Turns the camera by 0.1 degrees per unit of offset; the pitch is clamped to +-89.
    void processMouse(double xOffset, double yOffset);
    /// Zooms: subtracts the offset from the field of view, which is clamped to 1 .. 45.
    void processScroll(double yOffset);
    /// Goes back to the start position, direction and field of view.
    void resetView();

   private:
    glm::vec3 position_{glm::vec3{0.0, 0.0, 3.0}};
    glm::vec3 front_{glm::vec3{0.0, 0.0, -1.0}};
    glm::vec3 up_{glm::vec3{0.0, 1.0, 0.0}};
    const glm::vec3 worldUp_{glm::vec3{0.0, 1.0, 0.0}};
    double yaw_{-90.0};
    double pitch_{0.0};
    double fieldOfView_{45.0};

    void update_();
    void swap_(Camera& other);
};

}  // namespace Viewer
