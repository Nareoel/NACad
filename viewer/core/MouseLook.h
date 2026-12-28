#pragma once

#include <optional>
#include <glm/glm.hpp>

namespace Viewer {

/// Turns absolute cursor positions into offsets.
class MouseLook {
   public:
    /// The offset from the last position.
    ///
    /// \return `std::nullopt` for the first event, which only records the position, so the camera doesn't
    ///     jump when the cursor enters the window.
    std::optional<glm::dvec2> delta(double xPos, double yPos);
    /// Makes the next event a first event again, e.g. when the cursor was used for something else in between.
    void reset();

   private:
    std::optional<glm::dvec2> lastPos_;
};

}  // namespace Viewer
