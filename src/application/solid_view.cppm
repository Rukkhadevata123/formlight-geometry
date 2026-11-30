module;

#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pnt.hxx>

export module formlight_geometry.application.solid_view;

import std;
import formlight_geometry.geometry.brep.brep_face_properties;
import formlight_geometry.geometry.brep.brep_mesh;
import formlight_geometry.render.viewport.clip_transform;

export struct SelectedBRepFace
{
    TopoDS_Face face;
    BRepFaceProperties properties;
};

export struct SolidViewFrame
{
    gp_Pnt origin;
    double view_scale = 1.0;
    double linear_deflection_mm = 0.1;
};

export struct SolidView
{
    BRepMeshData mesh;
    SolidViewFrame frame;

    SolidView(const TopoDS_Solid &solid, const SolidViewFrame &frame);
    [[nodiscard]] SolidView with_edit(const TopoDS_Solid &result) const;
    [[nodiscard]] std::optional<SelectedBRepFace> pick(const ClipTransform &transform, double ndc_x,
                                                       double ndc_y) const;
};

export [[nodiscard]] SolidView open_step_view(const std::filesystem::path &path);
