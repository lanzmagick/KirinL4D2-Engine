#include "kirin/model_inspector.hpp"
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"Usage: kirin_model_inspect <model.gltf|model.glb>\n";return 2;}
    const auto r=kirin::model::inspect(argv[1]);
    std::cout<<"Format: "<<r.format<<'\n'
      <<"Meshes: "<<r.mesh_count<<" | Primitives: "<<r.primitive_count
      <<" | Vertices: "<<r.vertex_count<<" | Indices: "<<r.index_count
      <<" | Triangles: "<<r.triangle_count<<'\n'
      <<"Nodes: "<<r.node_count<<" | Scenes: "<<r.scene_count
      <<" | Skins: "<<r.skin_count<<" | Joints: "<<r.joint_count
      <<" | Skinned meshes: "<<r.skinned_mesh_count<<" | Skinned vertices: "<<r.skinned_vertex_count<<'\n'
      <<"Normals: "<<r.normal_vertex_count<<" | UV0: "<<r.texcoord_vertex_count
      <<" | Materials: "<<r.material_count<<" | Animations: "<<r.animation_count
      <<" | Buffer bytes: "<<r.buffer_bytes<<'\n';
    if(r.has_bounds)std::cout<<"Bounds min: "<<r.bounds_min[0]<<", "<<r.bounds_min[1]<<", "<<r.bounds_min[2]
      <<" | max: "<<r.bounds_max[0]<<", "<<r.bounds_max[1]<<", "<<r.bounds_max[2]<<'\n';
    for(const auto& i:r.issues)
      std::cout<<(i.severity==kirin::model::Severity::Error?"ERROR ":"WARN  ")<<i.code<<": "<<i.message<<'\n';
    return r.valid()?0:1;
}
