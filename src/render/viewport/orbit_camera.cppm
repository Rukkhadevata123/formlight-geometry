module;

#include <gp_Dir.hxx>
#include <gp_Quaternion.hxx>
#include <gp_Vec.hxx>
#include <gp_XYZ.hxx>

export module formlight_geometry.render.viewport.orbit_camera;

import std;
import formlight_geometry.render.viewport.clip_transform;

export enum class ProjectionMode
{
    perspective,
    orthographic,
};

export class OrbitCamera
{
  public:
    OrbitCamera();
    void orbit(float delta_x, float delta_y);
    // Drag distances are fractions of the viewport's shorter framebuffer dimension.
    void pan(double horizontal_drag, double vertical_drag);
    void zoom(float wheel_delta);

    [[nodiscard]] ClipTransform clip_transform(std::uint32_t width, std::uint32_t height, ProjectionMode mode,
                                               double view_scale) const;

  private:
    static constexpr double initial_distance = 230.0;

    gp_Quaternion orientation_; // Camera-local right, up and towards-camera axes in world space.
    double distance_ = initial_distance;
    gp_XYZ target_{}; // In the normalized coordinates shared by the previews.
};

namespace
{
constexpr double view_half_extent = 85.0;
constexpr double radians_per_degree = std::numbers::pi / 180.0;
} // namespace

OrbitCamera::OrbitCamera()
{
    constexpr double azimuth = 45.0;
    constexpr double elevation = 32.5;
    orientation_ = gp_Quaternion(gp_Vec{0, 0, 1}, (90.0 + azimuth) * radians_per_degree) *
                   gp_Quaternion(gp_Vec{1, 0, 0}, (90.0 - elevation) * radians_per_degree);
}

void OrbitCamera::orbit(const float delta_x, const float delta_y)
{
    constexpr double degrees_per_pixel = 0.35;
    const double pixels = std::hypot(static_cast<double>(delta_x), static_cast<double>(delta_y));
    if (pixels == 0.0)
    {
        return;
    }
    // Compose in the current screen frame so drags stay continuous through either pole.
    const gp_Vec axis{-delta_y / pixels, -delta_x / pixels, 0.0};
    orientation_ *= gp_Quaternion(axis, pixels * degrees_per_pixel * radians_per_degree);
    orientation_.Normalize();
}

void OrbitCamera::pan(const double horizontal_drag, const double vertical_drag)
{
    const auto axes = orientation_.GetMatrix();
    const double visible_span = 2.0 * view_half_extent * distance_ / initial_distance;
    target_ += visible_span * (vertical_drag * axes.Column(2) - horizontal_drag * axes.Column(1));
}

void OrbitCamera::zoom(const float wheel_delta)
{
    constexpr double distance_per_notch = 1.15;
    constexpr double min_distance = 100.0;
    constexpr double max_distance = 800.0;
    distance_ = std::clamp(distance_ * std::pow(distance_per_notch, -wheel_delta), min_distance, max_distance);
}

ClipTransform OrbitCamera::clip_transform(const std::uint32_t width, const std::uint32_t height,
                                          const ProjectionMode mode, const double view_scale) const
{
    const auto axes = orientation_.GetMatrix();
    const gp_Dir right{axes.Column(1)}, up{axes.Column(2)}, towards_camera{axes.Column(3)};
    // Each row acts on (model position / view_scale - orbit target).
    const auto clip_row = [&](const gp_Dir &direction, const double scale, const double offset = 0.0) -> ClipRow
    {
        const gp_XYZ linear = direction.XYZ() * (scale / view_scale);
        const double translation = offset - scale * direction.XYZ().Dot(target_);
        return {static_cast<float>(linear.X()), static_cast<float>(linear.Y()), static_cast<float>(linear.Z()),
                static_cast<float>(translation)};
    };
    const double focal_scale = initial_distance * std::min(width, height) / view_half_extent;
    const double focal_x = focal_scale / width;
    const double focal_y = focal_scale / height;
    if (mode == ProjectionMode::orthographic)
    {
        constexpr double depth_extent = 200.0;
        return {
            .x = clip_row(right, focal_x / distance_),
            .y = clip_row(up, -focal_y / distance_),
            .z = clip_row(towards_camera, -1.0 / depth_extent, 0.5),
            .w = {0.0F, 0.0F, 0.0F, 1.0F},
        };
    }

    // Perspective zoom moves the eye along the orbit radius. Vulkan depth after division is in [0, 1].
    constexpr double near_plane = 10.0;
    constexpr double far_plane = 1000.0;
    constexpr double depth_scale = far_plane / (far_plane - near_plane);
    return {
        .x = clip_row(right, focal_x),
        .y = clip_row(up, -focal_y),
        .z = clip_row(towards_camera, -depth_scale, depth_scale * (distance_ - near_plane)),
        .w = clip_row(towards_camera, -1.0, distance_),
    };
}
