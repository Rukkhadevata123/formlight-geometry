#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Writer.hxx>
#include <TopoDS_Solid.hxx>
#include <cstdio>
#include <cstdlib>
#include <gp_Pnt.hxx>

import std;
import formlight_geometry.document.step_solid;
import formlight_geometry.test.support.project_test_directory;

namespace
{
using formlight_geometry::document::read_step_solid;
using formlight_geometry::document::write_step_solid;

void check_box_round_trip(const std::filesystem::path &file)
{
    const gp_Pnt lower{-12.0, 7.5, 3.0};
    const gp_Pnt upper{18.0, 20.0, 23.0};
    write_step_solid(file, BRepPrimAPI_MakeBox(lower, upper).Solid());
    const auto imported = read_step_solid(file);

    Bnd_Box bounds;
    BRepBndLib::AddOptimal(imported, bounds, false, false);
    constexpr double tolerance_mm = 1e-7;
    if (!(bounds.CornerMin().Distance(lower) <= tolerance_mm && bounds.CornerMax().Distance(upper) <= tolerance_mm))
    {
        throw std::runtime_error("STEP round trip changed the box coordinates or dimensions");
    }

    GProp_GProps volume;
    BRepGProp::VolumeProperties(imported, volume, true);
    constexpr double expected_volume_mm3 = 30.0 * 12.5 * 20.0;
    if (!(std::abs(volume.Mass() - expected_volume_mm3) <= expected_volume_mm3 * 1e-9))
    {
        throw std::runtime_error(
            std::format("Expected a box volume of {} mm^3, got {}", expected_volume_mm3, volume.Mass()));
    }
}

void check_multiple_roots_rejected(const std::filesystem::path &file)
{
    STEPControl_Writer writer;
    for (double x : {0.0, 10.0})
    {
        const auto box = BRepPrimAPI_MakeBox(gp_Pnt{x, 0, 0}, 2, 3, 4).Solid();
        if (writer.Transfer(box, STEPControl_ManifoldSolidBrep) != IFSelect_RetDone)
        {
            throw std::runtime_error("Could not prepare a two-root STEP file");
        }
    }
    {
        std::ofstream output(file, std::ios::binary);
        if (writer.WriteStream(output) != IFSelect_RetDone || !output)
        {
            throw std::runtime_error("Could not write the two-root STEP file");
        }
    }

    try
    {
        (void)read_step_solid(file);
    }
    catch (const std::runtime_error &)
    {
        return;
    }
    throw std::runtime_error("Single-solid import accepted two STEP roots");
}

void check_null_export_preserves_file(const std::filesystem::path &file)
{
    const auto box = BRepPrimAPI_MakeBox(2, 3, 4).Solid();
    write_step_solid(file, box);
    try
    {
        write_step_solid(file, TopoDS_Solid{});
    }
    catch (const std::invalid_argument &)
    {
        const auto original = read_step_solid(file);
        GProp_GProps volume;
        BRepGProp::VolumeProperties(original, volume, true);
        if (!(std::abs(volume.Mass() - 24.0) <= 1e-9))
        {
            throw std::runtime_error("Rejected STEP export changed the previous solid");
        }
        return;
    }
    throw std::runtime_error("STEP export accepted a null solid");
}
} // namespace

int main()
{
    try
    {
        const ProjectTestDirectory directory;
        check_box_round_trip(directory.path / u8"长方体.step");
        check_multiple_roots_rejected(directory.path / "two-roots.step");
        check_null_export_preserves_file(directory.path / "existing.step");
        return EXIT_SUCCESS;
    }
    catch (const std::exception &error)
    {
        std::println(stderr, "occt_step_solid_check: {}", error.what());
        return EXIT_FAILURE;
    }
}
