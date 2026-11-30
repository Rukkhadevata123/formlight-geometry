module;

#include <TopoDS_Solid.hxx>

export module formlight_geometry.document.step_solid;

import std;

export namespace formlight_geometry::document
{
// Coordinates are in millimeters. A single solid may be wrapped in single-child STEP compounds.
[[nodiscard]] TopoDS_Solid read_step_solid(const std::filesystem::path &path);
void write_step_solid(const std::filesystem::path &path, const TopoDS_Solid &solid);
} // namespace formlight_geometry::document
