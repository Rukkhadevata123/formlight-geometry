module;

#include <TopoDS_Face.hxx>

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

export struct SolidView
{
    BRepMeshData mesh;
    double view_scale = 1.0;

    [[nodiscard]] std::optional<SelectedBRepFace> pick(const ClipTransform &transform, double ndc_x,
                                                       double ndc_y) const;
};

export [[nodiscard]] SolidView open_step_view(const std::filesystem::path &path);
