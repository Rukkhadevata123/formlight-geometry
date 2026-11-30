import std;
import formlight_geometry.render.viewport.orbit_camera;
import formlight_geometry.render.viewport.clip_transform;

namespace
{
bool same_row(const ClipRow &a, const ClipRow &b, double sign = 1.0)
{
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (!(std::abs(a[i] - sign * b[i]) < 1e-6))
        {
            return false;
        }
    }
    return true;
}
} // namespace

void orbit_camera()
{
    constexpr float quarter_turn = 90.0F / 0.35F;
    for (auto mode : {ProjectionMode::orthographic, ProjectionMode::perspective})
    {
        OrbitCamera camera;
        const auto view = [&] { return camera.clip_transform(600, 600, mode, 1.0); };
        const auto start = view();
        camera.orbit(0, 2 * quarter_turn);
        const auto inverted = view();
        if (!same_row(start.x, inverted.x) || !same_row(start.y, inverted.y, -1) || !same_row(start.z, inverted.z, -1))
        {
            throw std::runtime_error("A half turn must continue through the pole to the opposite side");
        }
        camera.orbit(0, 2 * quarter_turn);
        const auto full_turn = view();
        if (!same_row(start.x, full_turn.x) || !same_row(start.y, full_turn.y) || !same_row(start.z, full_turn.z))
        {
            throw std::runtime_error("A full vertical orbit must return to the original view");
        }

        // Conjugating a pitch by a quarter-turn yaw rolls the view about its sight line.
        camera.orbit(quarter_turn, 0);
        camera.orbit(0, quarter_turn);
        camera.orbit(-quarter_turn, 0);
        const auto rolled = view();
        if (!same_row(start.z, rolled.z) || !(same_row(start.x, rolled.y) || same_row(start.x, rolled.y, -1)))
        {
            throw std::runtime_error("Combined drags must allow a quarter roll about the sight line");
        }
    }
}
