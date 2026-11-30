module;

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pnt.hxx>

module formlight_geometry.application.solid_view;

import std;
import formlight_geometry.document.step_solid;
import formlight_geometry.geometry.brep.brep_face_properties;
import formlight_geometry.geometry.brep.brep_mesh;
import formlight_geometry.render.viewport.brep_face_picking;
import formlight_geometry.render.viewport.clip_transform;

SolidView::SolidView(const TopoDS_Solid &solid, const SolidViewFrame &framing)
    : mesh(triangulate_brep(solid, framing.origin, framing.linear_deflection_mm)), frame(framing)
{
}

std::optional<SelectedBRepFace> SolidView::pick(const ClipTransform &transform, double ndc_x, double ndc_y) const
{
    const auto index = pick_brep_face(mesh, transform, ndc_x, ndc_y);
    if (!index)
    {
        return std::nullopt;
    }
    return SelectedBRepFace{mesh.faces.at(*index).face, inspect_brep_face(mesh, *index)};
}

SolidView SolidView::with_edit(const TopoDS_Solid &result) const
{
    if (result.IsNull() || !BRepCheck_Analyzer{result}.IsValid())
    {
        throw std::invalid_argument("A solid edit must produce one valid solid");
    }
    return {result, frame};
}

SolidView open_step_view(const std::filesystem::path &path)
{
    const auto solid = formlight_geometry::document::read_step_solid(path);
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(solid, bounds, false, false);
    if (bounds.IsVoid() || bounds.IsOpen())
    {
        throw std::runtime_error("Cannot frame an empty or unbounded STEP solid");
    }
    const auto lower = bounds.CornerMin();
    const auto upper = bounds.CornerMax();
    const gp_Pnt center{std::midpoint(lower.X(), upper.X()), std::midpoint(lower.Y(), upper.Y()),
                        std::midpoint(lower.Z(), upper.Z())};
    const double diagonal = lower.Distance(upper);
    if (!std::isfinite(diagonal) || diagonal <= 0.0)
    {
        throw std::runtime_error("STEP solid has no finite extent");
    }

    // The default camera fits a sphere of diameter 120 in either projection.
    constexpr double framed_diagonal = 120.0;
    const SolidViewFrame frame{
        .origin = center, .view_scale = diagonal / framed_diagonal, .linear_deflection_mm = diagonal * 0.001};
    return {solid, frame};
}
