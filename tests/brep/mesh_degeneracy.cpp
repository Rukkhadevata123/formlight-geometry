#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRep_Builder.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS_Face.hxx>

import std;
import formlight_geometry.geometry.brep.brep_mesh;
import formlight_geometry.render.viewport.brep_face_picking;
import formlight_geometry.render.viewport.clip_transform;

void mesh_degeneracy()
{
    // The fourth node belongs only to the collinear triangle.
    occ::handle<Poly_Triangulation> triangles = new Poly_Triangulation(4, 2, false);
    triangles->SetNode(1, {0, 0, 0});
    triangles->SetNode(2, {1, 0, 0});
    triangles->SetNode(3, {0, 1, 0});
    triangles->SetNode(4, {0.5, 0, 0});
    triangles->SetTriangle(1, {1, 2, 4});
    triangles->SetTriangle(2, {1, 2, 3});
    TopoDS_Face face;
    BRep_Builder{}.MakeFace(face, triangles);
    const auto mesh = triangulate_brep(face, {}, 0.1);
    if (mesh.vertices.size() != 3 || mesh.indices.size() != 3 || mesh.faces.size() != 1 ||
        mesh.faces.front().first_index != 0 || mesh.faces.front().index_count != 3)
    {
        throw std::runtime_error("Expected only the drawable triangle and its three referenced nodes");
    }
    constexpr ClipTransform top{.x = {1, 0, 0, 0}, .y = {0, -1, 0, 0}, .z = {0, 0, -1, 0.5F}, .w = {0, 0, 0, 1}};
    const auto hit = pick_brep_face(mesh, top, 0.25, -0.25);
    if (!hit || !mesh.faces.at(*hit).face.IsSame(face))
    {
        throw std::runtime_error("Filtering a degenerate triangle broke the pick-to-face mapping");
    }

    const auto sphere = triangulate_brep(BRepPrimAPI_MakeSphere(20).Shape(), {}, 0.1);
    for (const auto &vertex : sphere.vertices)
    {
        const auto &[x, y, z] = vertex.normal;
        if (!(std::abs(std::hypot(x, y, z) - 1.0) < 1e-5))
        {
            throw std::runtime_error("Expected finite unit normals on the tessellated sphere");
        }
    }
}
