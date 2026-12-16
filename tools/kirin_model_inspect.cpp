#include "kirin/model_inspector.hpp"
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: kirin_model_inspect <model.gltf|model.glb>\n";
        return 2;
    }
    const auto r = kirin::model::inspect(argv[1]);
    std::cout << "Format: " << r.format << '\n'
              << "Meshes: " << r.mesh_count << " | Primitives: " << r.primitive_count
              << " | Vertices: " << r.vertex_count << " | Triangles: " << r.triangle_count << '\n'
              << "Nodes: " << r.node_count << " | Scenes: " << r.scene_count
              << " | Skins: " << r.skin_count << " | Joints: " << r.joint_count
              << " | Skinned meshes: " << r.skinned_mesh_count << '\n'
              << "Materials: " << r.material_count << " | Animations: " << r.animation_count
              << " | Errors: " << r.error_count() << '\n';
    for (const auto& i : r.issues)
        std::cout << (i.severity == kirin::model::Severity::Error ? "ERROR " : "WARN  ")
                  << i.code << ": " << i.message << '\n';
    return r.valid() ? 0 : 1;
}
