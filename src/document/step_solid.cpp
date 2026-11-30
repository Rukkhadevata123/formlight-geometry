module;

#include <BRepCheck_Analyzer.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Iterator.hxx>
#include <TopoDS_Solid.hxx>

module formlight_geometry.document.step_solid;

import std;
import formlight_geometry.document.project_io;

namespace formlight_geometry::document
{
TopoDS_Solid read_step_solid(const std::filesystem::path &path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Could not open the STEP file");
    }

    STEPControl_Reader reader;
    const auto name = path.u8string();
    const std::string utf8_name(name.begin(), name.end());
    if (reader.ReadStream(utf8_name.c_str(), input) != IFSelect_RetDone)
    {
        throw std::runtime_error("Could not parse the STEP file");
    }
    reader.SetSystemLengthUnit(1.0); // Millimeters.
    if (reader.NbRootsForTransfer() != 1 || !reader.TransferRoot(1))
    {
        throw std::runtime_error("Expected one transferable STEP root");
    }

    auto shape = reader.OneShape();
    while (!shape.IsNull() && shape.ShapeType() == TopAbs_COMPOUND)
    {
        TopoDS_Iterator children(shape);
        if (!children.More())
        {
            throw std::runtime_error("Empty STEP compound");
        }
        const auto child = children.Value();
        children.Next();
        if (children.More())
        {
            throw std::runtime_error("Expected a single STEP solid");
        }
        shape = child;
    }

    if (shape.IsNull() || shape.ShapeType() != TopAbs_SOLID || !BRepCheck_Analyzer{shape}.IsValid())
    {
        throw std::runtime_error("STEP root did not produce one valid solid");
    }
    return TopoDS::Solid(shape);
}

void write_step_solid(const std::filesystem::path &path, const TopoDS_Solid &solid)
{
    if (solid.IsNull() || !BRepCheck_Analyzer{solid}.IsValid())
    {
        throw std::invalid_argument("STEP export requires a valid solid");
    }

    STEPControl_Writer writer;
    if (writer.Transfer(solid, STEPControl_ManifoldSolidBrep) != IFSelect_RetDone)
    {
        throw std::runtime_error("Could not translate the solid to STEP");
    }

    const auto write_model = [&writer](std::ostream &output)
    {
        if (writer.WriteStream(output) != IFSelect_RetDone)
        {
            throw std::runtime_error("Could not write the STEP data");
        }
    };
    if (const auto saved = io::write_atomically(path, write_model); !saved)
    {
        throw std::runtime_error(saved.error());
    }
}
} // namespace formlight_geometry::document
