module;

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Solid.hxx>

export module formlight_geometry.document.plate_step;

import std;

namespace formlight_geometry::document
{
export struct PlateMeasurements
{
    double volume_mm3;
    double hole_wall_area_mm2;
};

namespace
{
PlateMeasurements measure_plate(const TopoDS_Solid &plate)
{
    std::optional<double> wall_area;
    for (TopExp_Explorer faces{plate, TopAbs_FACE}; faces.More(); faces.Next())
    {
        const auto &face = TopoDS::Face(faces.Current());
        if (BRepAdaptor_Surface{face}.GetType() == GeomAbs_Cylinder)
        {
            if (wall_area)
            {
                throw std::runtime_error("Expected one cylindrical hole wall, found multiple cylindrical faces");
            }
            GProp_GProps surface;
            BRepGProp::SurfaceProperties(face, surface);
            wall_area = surface.Mass();
        }
    }
    if (!wall_area)
    {
        throw std::runtime_error("Plate has no cylindrical hole wall");
    }

    GProp_GProps volume;
    BRepGProp::VolumeProperties(plate, volume, true);
    return {.volume_mm3 = volume.Mass(), .hole_wall_area_mm2 = *wall_area};
}
} // namespace

export [[nodiscard]] PlateMeasurements verify_plate_step(const TopoDS_Solid &original, const TopoDS_Solid &imported)
{
    const auto expected = measure_plate(original);
    const auto actual = measure_plate(imported);
    const auto matches = [](double before, double after) { return std::abs(after - before) <= 1e-8 * before; };
    if (!matches(expected.volume_mm3, actual.volume_mm3) ||
        !matches(expected.hole_wall_area_mm2, actual.hole_wall_area_mm2))
    {
        throw std::runtime_error(std::format(
            "STEP mismatch: volume {} vs {} mm^3, wall area {} vs {} mm^2 (file vs plate)", actual.volume_mm3,
            expected.volume_mm3, actual.hole_wall_area_mm2, expected.hole_wall_area_mm2));
    }
    return actual;
}
} // namespace formlight_geometry::document
