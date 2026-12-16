#include "kirin/c_api.h"
#include "kirin/model_inspector.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
namespace fs = std::filesystem;
namespace {
const std::string kJson =
 R"json({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"skin":0,"children":[1]},{"name":"root_joint"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"skins":[{"joints":[1]}],"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA","byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,1]}]})json";
bool write_text(const fs::path& p, const std::string& s) {
    std::ofstream o(p, std::ios::binary); o.write(s.data(), static_cast<std::streamsize>(s.size()));
    return static_cast<bool>(o);
}
void put_u32(std::ofstream& o, std::uint32_t v) {
    const char b[4] = {static_cast<char>(v), static_cast<char>(v >> 8U),
        static_cast<char>(v >> 16U), static_cast<char>(v >> 24U)};
    o.write(b, sizeof(b));
}
bool write_glb(const fs::path& p, std::string json) {
    while (json.size() % 4) json.push_back(' ');
    constexpr std::uint32_t jt=0x4e4f534aU, bt=0x004e4942U, bs=36U;
    const auto js=static_cast<std::uint32_t>(json.size()), total=12U+8U+js+8U+bs;
    std::ofstream o(p, std::ios::binary); if (!o) return false;
    put_u32(o,0x46546c67U); put_u32(o,2U); put_u32(o,total);
    put_u32(o,js); put_u32(o,jt); o.write(json.data(), static_cast<std::streamsize>(json.size()));
    put_u32(o,bs); put_u32(o,bt);
    const std::vector<char> bin(bs,'\0'); o.write(bin.data(),static_cast<std::streamsize>(bin.size()));
    return static_cast<bool>(o);
}
}
int main() {
    const fs::path root=fs::temp_directory_path()/"kirin_model_inspector_test";
    fs::remove_all(root); fs::create_directories(root);
    const fs::path gltf=root/"valid.gltf"; if (!write_text(gltf,kJson)) return 1;
    const auto a=kirin::model::inspect(gltf);
    if (!a.valid() || a.format!="gltf") return 2;
    if (a.mesh_count!=1 || a.primitive_count!=1 || a.vertex_count!=3 || a.triangle_count!=1 ||
        a.node_count!=2 || a.skin_count!=1 || a.joint_count!=1 || a.skinned_mesh_count!=1) return 3;
    std::string glb_json=kJson;
    const std::string uri=R"json("uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",)json";
    const auto pos=glb_json.find(uri); if (pos==std::string::npos) return 4;
    glb_json.replace(pos,uri.size(),"");
    const fs::path glb=root/"valid.glb"; if (!write_glb(glb,glb_json)) return 5;
    const auto b=kirin::model::inspect(glb);
    if (!b.valid() || b.format!="glb" || b.vertex_count!=3 || b.joint_count!=1) return 6;
    const fs::path broken=root/"broken.gltf";
    if (!write_text(broken,R"json({"asset":{"version":"2.0"},"meshes":[)json")) return 7;
    if (kirin::model::inspect(broken).valid()) return 8;
    const fs::path old=root/"old.gltf";
    if (!write_text(old,R"json({"asset":{"version":"1.0"}})json")) return 9;
    if (kirin::model::inspect(old).valid()) return 10;
    const fs::path obj=root/"unsupported.obj"; if (!write_text(obj,"not glTF")) return 11;
    if (kirin::model::inspect(obj).valid()) return 12;
    char error[256]={}; std::size_t required=0;
    auto status=kirin_inspect_model_json(gltf.string().c_str(),nullptr,0,&required,error,sizeof(error));
    if (status!=KIRIN_STATUS_BUFFER_TOO_SMALL || !required) return 13;
    std::vector<char> json(required,'\0');
    status=kirin_inspect_model_json(gltf.string().c_str(),json.data(),json.size(),&required,error,sizeof(error));
    if (status!=KIRIN_STATUS_OK || std::string(json.data()).find("\"joint_count\":1")==std::string::npos) return 14;
    fs::remove_all(root); return 0;
}
