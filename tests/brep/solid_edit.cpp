#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <gp_Trsf.hxx>

import std;
import formlight_geometry.application.solid_view;
import formlight_geometry.document.step_solid;
import formlight_geometry.render.viewport.clip_transform;
import formlight_geometry.test.support.project_test_directory;

void solid_edit()
{
    const ProjectTestDirectory directory;
    const auto path = directory.path / "box.step";
    const auto box = BRepPrimAPI_MakeBox(gp_Pnt{125, -60, 300}, 40, 30, 20).Solid();
    formlight_geometry::document::write_step_solid(path, box);
    const SolidView original = open_step_view(path);
    constexpr ClipTransform top{
        .x = {1.F / 40, 0, 0, 0}, .y = {0, -1.F / 40, 0, 0}, .z = {0, 0, -1.F / 100, 0.5F}, .w = {0, 0, 0, 1}};
    const auto selected = original.pick(top, 0, 0);
    if (!selected || selected->properties.surface_type != GeomAbs_Plane)
    {
        throw std::runtime_error("Expected to pick the top planar face");
    }
    const BRepAdaptor_Surface surface(selected->face);
    auto normal = surface.Plane().Axis().Direction();
    if (selected->face.Orientation() == TopAbs_REVERSED)
    {
        normal.Reverse();
    }
    constexpr double distance_mm = 7.25;
    gp_Trsf move;
    move.SetTranslation(gp_Vec(normal) * distance_mm);
    const auto moved = TopoDS::Solid(original.mesh.source_shape.Moved(TopLoc_Location{move}));
    const SolidView edited = original.with_edit(moved);

    GProp_GProps volume;
    BRepGProp::VolumeProperties(edited.mesh.source_shape, volume, true);
    const gp_Pnt expected_center{145, -45, 310 + distance_mm};
    if (volume.CentreOfMass().Distance(expected_center) > 1e-7 || std::abs(volume.Mass() - 24000) > 1e-6)
    {
        throw std::runtime_error("Translation along the picked normal changed the volume or misplaced the centroid");
    }
    const auto top_z = [](const SolidView &view)
    {
        const auto vertex =
            std::ranges::max_element(view.mesh.vertices, {}, [](const auto &v) { return v.position[2]; });
        return vertex->position[2];
    };
    if (edited.frame.origin.Distance(original.frame.origin) > 1e-9 ||
        edited.frame.view_scale != original.frame.view_scale ||
        std::abs(top_z(edited) - top_z(original) - distance_mm) > 1e-5)
    {
        throw std::runtime_error("The preview must show the displacement in the original camera frame");
    }
    const auto next_face = edited.pick(top, 0, 0);
    if (!next_face || next_face->face.IsSame(selected->face) ||
        !next_face->face.IsSame(edited.mesh.faces.at(next_face->properties.face_index).face))
    {
        throw std::runtime_error("Picking after an edit must resolve to the replacement topology");
    }

    try
    {
        (void)edited.with_edit(TopoDS_Solid{});
    }
    catch (const std::invalid_argument &)
    {
        return;
    }
    throw std::runtime_error("Solid view accepted a null edit result");
}
