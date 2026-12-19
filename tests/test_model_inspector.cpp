#include "kirin/c_api.h"
#include "kirin/model_inspector.hpp"
#include "kirin/smd_validator.hpp"
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
#include <vector>
namespace fs=std::filesystem;
namespace {
int fail_test(int code) {
    std::cerr << "model_inspector regression failed at assertion " << code << '\n';
    return code;
}
void u16(std::vector<unsigned char>& out,std::uint16_t v){out.push_back(v&255U);out.push_back((v>>8U)&255U);}
void f32(std::vector<unsigned char>& out,float v){
    std::uint32_t bits=0;std::memcpy(&bits,&v,sizeof(bits));
    for(unsigned n=0;n<4;++n)out.push_back(static_cast<unsigned char>((bits>>(n*8U))&255U));
}
std::string b64(const std::vector<unsigned char>& data){
    static constexpr char a[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;out.reserve(((data.size()+2)/3)*4);
    for(std::size_t i=0;i<data.size();i+=3){
        const std::uint32_t x=data[i],y=i+1<data.size()?data[i+1]:0,z=i+2<data.size()?data[i+2]:0;
        const std::uint32_t v=(x<<16U)|(y<<8U)|z;
        out.push_back(a[(v>>18U)&63U]);out.push_back(a[(v>>12U)&63U]);
        out.push_back(i+1<data.size()?a[(v>>6U)&63U]:'=');
        out.push_back(i+2<data.size()?a[v&63U]:'=');
    }return out;
}
std::vector<unsigned char> binary(bool bad=false){
    std::vector<unsigned char> b;
    const float p[]={0,0,0,1,0,0,0,1,0};for(float x:p)f32(b,x);
    const float n[]={0,0,1,0,0,1,0,0,1};for(float x:n)f32(b,x);
    const float uv[]={0,0,1,0,0,1};for(float x:uv)f32(b,x);
    for(int i=0;i<12;++i)b.push_back(0);
    const float w[]={1,0,0,0,1,0,0,0,1,0,0,0};for(float x:w)f32(b,x);
    u16(b,0);u16(b,1);u16(b,bad?99:2);return b;
}
std::string json(const std::string& uri,std::size_t size){
    std::string buffer=R"json({"byteLength":)json"+std::to_string(size);
    if(!uri.empty())buffer+=R"json(,"uri":")json"+uri+'"';buffer+='}';
    return R"json({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"mesh":0,"skin":0,"children":[1]},{"name":"root_joint"}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,
"JOINTS_0":3,"WEIGHTS_0":4},"indices":5,"material":0}]}],"skins":[{"joints":[1]}],
"images":[{"uri":"textures/body.png"},{"uri":"../outside.png"}],"textures":[{"source":0},{"source":1}],
"materials":[{"name":"body","alphaMode":"MASK","alphaCutoff":0.42,"doubleSided":true,"pbrMetallicRoughness":{"baseColorFactor":[0.8,0.7,0.6,1.0],"metallicFactor":0.2,"roughnessFactor":0.7,"baseColorTexture":{"index":0}},"normalTexture":{"index":1}}],
"buffers":[)json"+buffer+R"json(],"bufferViews":[
{"buffer":0,"byteOffset":0,"byteLength":36,"target":34962},
{"buffer":0,"byteOffset":36,"byteLength":36,"target":34962},
{"buffer":0,"byteOffset":72,"byteLength":24,"target":34962},
{"buffer":0,"byteOffset":96,"byteLength":12,"target":34962},
{"buffer":0,"byteOffset":108,"byteLength":48,"target":34962},
{"buffer":0,"byteOffset":156,"byteLength":6,"target":34963}],
"accessors":[
{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
{"bufferView":3,"componentType":5121,"count":3,"type":"VEC4"},
{"bufferView":4,"componentType":5126,"count":3,"type":"VEC4"},
{"bufferView":5,"componentType":5123,"count":3,"type":"SCALAR"}]})json";
}
bool text_file(const fs::path& p,const std::string& s){
    std::ofstream o(p,std::ios::binary);o.write(s.data(),static_cast<std::streamsize>(s.size()));return !!o;
}
bool bin_file(const fs::path& p,const std::vector<unsigned char>& b){
    std::ofstream o(p,std::ios::binary);o.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));return !!o;
}
void u32(std::ofstream& o,std::uint32_t v){
    const char b[4]={static_cast<char>(v),static_cast<char>(v>>8U),static_cast<char>(v>>16U),static_cast<char>(v>>24U)};
    o.write(b,sizeof(b));
}
bool glb_file(const fs::path& p,std::string j,const std::vector<unsigned char>& source){
    while(j.size()%4)j.push_back(' ');
    auto b=source;while(b.size()%4)b.push_back(0);
    const auto js=static_cast<std::uint32_t>(j.size()),bs=static_cast<std::uint32_t>(b.size());
    std::ofstream o(p,std::ios::binary);if(!o)return false;
    u32(o,0x46546c67U);u32(o,2);u32(o,12U+8U+js+8U+bs);
    u32(o,js);u32(o,0x4e4f534aU);o.write(j.data(),static_cast<std::streamsize>(j.size()));
    u32(o,bs);u32(o,0x004e4942U);
    o.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));return !!o;
}
}
int main(){
    const fs::path root=fs::temp_directory_path()/"kirin_model_inspector_test";
    fs::remove_all(root);fs::create_directories(root);
    const auto data=binary();
    const fs::path texture_dir=root/"textures";
    fs::create_directories(texture_dir);
    if(!text_file(texture_dir/"body.png","local texture fixture"))return fail_test(38);

    const std::string uri="data:application/octet-stream;base64,"+b64(data);
    const auto gltf=root/"valid.gltf";
    if(!text_file(gltf,json(uri,data.size())))return fail_test(1);
    const auto a=kirin::model::inspect(gltf);
    if(!a.valid()||a.format!="gltf") {
        std::cerr<<"Initial glTF inspection failed; format="<<a.format
                 <<" issue_count="<<a.issues.size()<<'\\n';
        for(const auto& item:a.issues)
            std::cerr<<item.code<<": "<<item.message<<'\\n';
        return fail_test(2);
    }
    if(a.mesh_count!=1||a.primitive_count!=1||a.vertex_count!=3||a.index_count!=3||
       a.triangle_count!=1||a.node_count!=2||a.skin_count!=1||a.joint_count!=1||
       a.skinned_mesh_count!=1||a.skinned_vertex_count!=3||a.normal_vertex_count!=3||
       a.texcoord_vertex_count!=3||a.buffer_bytes!=data.size()||!a.has_bounds)return fail_test(3);
    if(a.bounds_min[0]!=0||a.bounds_min[1]!=0||a.bounds_max[0]!=1||a.bounds_max[1]!=1)return fail_test(4);
    const auto glb=root/"valid.glb";
    if(!glb_file(glb,json("",data.size()),data))return fail_test(5);
    const auto g=kirin::model::inspect(glb);
    if(!g.valid()||g.format!="glb"||g.vertex_count!=3||g.joint_count!=1)return fail_test(6);
    const auto external_bin=root/"mesh.bin",external_gltf=root/"external.gltf";
    if(!bin_file(external_bin,data)||!text_file(external_gltf,json("mesh.bin",data.size())))return fail_test(7);
    if(!kirin::model::inspect(external_gltf).valid())return fail_test(8);
    const auto bad=binary(true);
    const auto bad_file=root/"bad_index.gltf";
    if(!text_file(bad_file,json("data:application/octet-stream;base64,"+b64(bad),bad.size())))return fail_test(9);
    if(kirin::model::inspect(bad_file).valid())return fail_test(10);
    const auto broken=root/"broken.gltf";if(!text_file(broken,R"json({"asset":{"version":"2.0"},"meshes":[)json"))return fail_test(11);
    if(kirin::model::inspect(broken).valid())return fail_test(12);
    const auto old=root/"old.gltf";if(!text_file(old,R"json({"asset":{"version":"1.0"}})json"))return fail_test(13);
    if(kirin::model::inspect(old).valid())return fail_test(14);
    const auto obj=root/"unsupported.obj";if(!text_file(obj,"not glTF"))return fail_test(15);
    if(kirin::model::inspect(obj).valid())return fail_test(16);
    const auto outside=root.parent_path()/"kirin_model_escape.bin";
    if(!bin_file(outside,data))return fail_test(17);
    const auto escaped=root/"escaped.gltf";
    if(!text_file(escaped,json("../kirin_model_escape.bin",data.size())))return fail_test(18);
    if(kirin::model::inspect(escaped).valid())return fail_test(19);
    char error[256]={};std::size_t required=0;
    auto status=kirin_inspect_model_json(gltf.string().c_str(),nullptr,0,&required,error,sizeof(error));
    if(status!=KIRIN_STATUS_BUFFER_TOO_SMALL||!required)return fail_test(20);
    std::vector<char> report(required,'\0');
    status=kirin_inspect_model_json(gltf.string().c_str(),report.data(),report.size(),&required,error,sizeof(error));
    if(status!=KIRIN_STATUS_OK||std::string(report.data()).find("\"skinned_vertex_count\":3")==std::string::npos||
       std::string(report.data()).find("\"triangle_count\":1")==std::string::npos)return fail_test(21);
    const fs::path exported=root/"source_export";
    std::string export_error;
    const auto export_status=kirin::model::export_source_files(gltf,exported,"test_model",export_error);
    if(export_status!=kirin::model::ExportStatus::Success) {
        std::cerr<<"Model source export failed: status="<<static_cast<int>(export_status)
                 <<" error="<<export_error<<'\n';
        return fail_test(22);
    }
    std::ifstream smd_input(exported/"test_model.smd",std::ios::binary);
    std::ifstream qc_input(exported/"test_model.qc",std::ios::binary);
    const std::string smd((std::istreambuf_iterator<char>(smd_input)),std::istreambuf_iterator<char>());
    const std::string qc((std::istreambuf_iterator<char>(qc_input)),std::istreambuf_iterator<char>());
    smd_input.close();
    qc_input.close();
    if(smd.find("version 1\nnodes\n0 \"root_joint\" -1\nend\nskeleton\ntime 0\n")==std::string::npos)return fail_test(22);
    if(smd.find("triangles\n")==std::string::npos||smd.find(" 1 0 1.000000")==std::string::npos)return fail_test(23);
    if(qc.find("$modelname \"models/kirin/test_model.mdl\"")==std::string::npos||
       qc.find("$body \"body\" \"test_model.smd\"")==std::string::npos||
       qc.find("$sequence \"idle\" \"test_model.smd\" fps 30")==std::string::npos)return fail_test(24);
    std::ifstream manifest_file(exported/"materials.json",std::ios::binary);
    const std::string manifest((std::istreambuf_iterator<char>(manifest_file)),
                               std::istreambuf_iterator<char>());
    manifest_file.close();
    const bool manifest_checks=
       manifest.find("\"schema_version\": 1")!=std::string::npos&&
       manifest.find("\"name\":\"body\"")!=std::string::npos&&
       manifest.find("\"workflow\":\"metallic_roughness\"")!=std::string::npos&&
       manifest.find("\"base_color_factor\":[")!=std::string::npos&&
       manifest.find("\"uri\":\"textures/body.png\"")!=std::string::npos&&
       manifest.find("\"source\":\"rejected_path\",\"uri\":null")!=std::string::npos;
    if(!manifest_checks){
        std::cerr<<"Material manifest assertion failed:\n"<<manifest<<'\n';
        return fail_test(39);
    }

    const fs::path vmt_path=exported/"materials"/"models"/"kirin"/"body.vmt";
    std::ifstream vmt_input(vmt_path,std::ios::binary);
    const std::string vmt((std::istreambuf_iterator<char>(vmt_input)),
                          std::istreambuf_iterator<char>());
    vmt_input.close();
    if(vmt.find("VertexLitGeneric")==std::string::npos||
       vmt.find("\"$basetexture\" \"models/kirin/body_base\"")==std::string::npos||
       vmt.find("\"$alphatest\" \"1\"")==std::string::npos||
       vmt.find("\"$alphatestreference\" \"0.420000\"")==std::string::npos||
       vmt.find("\"$nocull\" \"1\"")==std::string::npos||
       vmt.find("\"$bumpmap\"")!=std::string::npos)return fail_test(42);


    if(kirin::model::export_source_files(gltf,exported,"../escape",export_error)!=
       kirin::model::ExportStatus::UnsupportedModel)return fail_test(25);
    const fs::path api_export=root/"api_export";
    char api_error[256]={};
    const auto api_status=kirin_export_model_source(
        gltf.string().c_str(),api_export.string().c_str(),"api_model",api_error,sizeof(api_error));
    if(api_status!=KIRIN_STATUS_OK||!fs::exists(api_export/"api_model.smd")||
       !fs::exists(api_export/"api_model.qc")||
       !fs::exists(api_export/"materials.json")||
       !fs::exists(api_export/"materials"/"models"/"kirin"/"body.vmt"))return fail_test(26);
    const auto smd_report=kirin::source::validate_smd_file(exported/"test_model.smd");
    if(!smd_report.valid||smd_report.bone_count!=1||smd_report.triangle_count!=1)return fail_test(27);
    char smd_error[256]={};
    if(kirin_validate_smd((exported/"test_model.smd").string().c_str(),
                          smd_error,sizeof(smd_error))!=KIRIN_STATUS_OK)return fail_test(28);
    const fs::path invalid_smd=root/"invalid.smd";
    if(!text_file(invalid_smd,"version 1\nnodes\n0 \"root\" 9\nend\n"))return fail_test(29);
    if(kirin::source::validate_smd_file(invalid_smd).valid)return fail_test(30);
    const fs::path forward_parent_smd=root/"forward_parent.smd";
    const std::string forward_parent_content=
        "version 1\nnodes\n0 \"child\" 1\n1 \"root\" -1\nend\n"
        "skeleton\ntime 0\n0 0 0 0 0 0 0\n1 0 0 0 0 0 0\nend\n"
        "triangles\nmaterial\n"
        "0 0 0 0 0 0 1 0 0 0\n"
        "0 1 0 0 0 0 1 1 0 0\n"
        "0 0 0 1 0 0 1 0 1 0\nend\n";
    if(!text_file(forward_parent_smd,forward_parent_content))return fail_test(31);
    const auto forward_report=kirin::source::validate_smd_file(forward_parent_smd);
    if(!forward_report.valid||forward_report.bone_count!=2)return fail_test(32);
    const fs::path skeleton_only_smd=root/"skeleton_only.smd";
    const std::string skeleton_only_content=
        "version 1\nnodes\n0 \"root\" -1\n1 \"pelvis\" 0\nend\n"
        "skeleton\ntime 0\n0 0 0 0 0 0 0\n1 0 0 10 0 0 0\nend\n"
        "triangles\nend\n";
    if(!text_file(skeleton_only_smd,skeleton_only_content))return fail_test(35);
    const auto skeleton_only=kirin::source::validate_smd_file(skeleton_only_smd,false);
    if(!skeleton_only.valid||skeleton_only.triangle_count!=0||
       skeleton_only.bones.size()!=2||skeleton_only.bones[1].name!="pelvis"||
       skeleton_only.bones[1].translation[2]!=10.0)return fail_test(36);
    if(kirin::source::validate_smd_file(skeleton_only_smd,true).valid)return fail_test(37);

    const fs::path cyclic_smd=root/"cyclic.smd";
    if(!text_file(cyclic_smd,"version 1\nnodes\n0 \"a\" 1\n1 \"b\" 0\nend\n"))return fail_test(33);
    if(kirin::source::validate_smd_file(cyclic_smd).valid)return fail_test(34);

    std::error_code cleanup_error;
    fs::remove_all(root,cleanup_error);
    if(cleanup_error)return fail_test(40);
    fs::remove(outside,cleanup_error);
    return cleanup_error?41:0;
}
