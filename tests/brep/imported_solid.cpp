#include <BRepPrimAPI_MakeBox.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pnt.hxx>

import std;
import formlight_geometry.application.solid_view;
import formlight_geometry.document.step_solid;
import formlight_geometry.geometry.brep.plate_with_hole;
import formlight_geometry.render.viewport.clip_transform;
import formlight_geometry.render.viewport.orbit_camera;
import formlight_geometry.test.support.project_test_directory;

namespace
{
void check_framing(const SolidView &view)
{
    const OrbitCamera camera;
    for (const auto mode : {ProjectionMode::perspective, ProjectionMode::orthographic})
    {
        for (const auto width : {480U, 1280U})
        {
            const auto clip = camera.clip_transform(width, 720, mode, view.frame.view_scale);
            for (const auto &vertex : view.mesh.vertices)
            {
                const auto &[x, y, z] = vertex.position;
                const auto project = [&](const ClipRow &r) { return r[0] * x + r[1] * y + r[2] * z + r[3]; };
                const double w = project(clip.w);
                if (!(w > 0 && std::abs(project(clip.x)) < w && std::abs(project(clip.y)) < w && project(clip.z) >= 0 &&
                      project(clip.z) <= w))
                {
                    throw std::runtime_error("A vertex of the imported box is outside the initial view");
                }
            }
            const auto face = view.pick(clip, 0, 0);
            if (!face || !face->face.IsSame(view.mesh.faces.at(face->properties.face_index).face))
            {
                throw std::runtime_error("Center pick did not resolve to a face of the imported solid");
            }
        }
    }
}
} // namespace

void imported_solid()
{
    using formlight_geometry::document::write_step_solid;
    const ProjectTestDirectory directory;
    const auto file = directory.path / u8"偏移模型.step";
    write_step_solid(file, BRepPrimAPI_MakeBox(gp_Pnt{1e6, -2e6, 3e6}, 1200, 450, 100).Solid());
    check_framing(open_step_view(file));

    constexpr double radius = 20.0;
    write_step_solid(file, cut_plate_with_hole({.length = 100, .width = 80, .height = 20}, radius));
    const auto plate = open_step_view(file);
    const ClipTransform oblique{
        .x = {1.F / 64, 0, 1.F / 64, 0},
        .y = {0, -1.F / 64, 0, 0},
        .z = {0, 0, -1.F / 128, 0.5F},
        .w = {0, 0, 0, 1},
    };
    const auto wall = plate.pick(oblique, 0.22, 0.1);
    const double wall_area = 2 * std::numbers::pi * radius * 20.0;
    if (!wall || !wall->face.IsSame(plate.mesh.faces.at(wall->properties.face_index).face) ||
        !(std::abs(wall->properties.area_mm2 - wall_area) <= wall_area * 1e-9))
    {
        throw std::runtime_error("Reopened plate did not expose the cylindrical hole wall");
    }
}
