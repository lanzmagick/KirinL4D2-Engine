#include "kirin/model_inspector.hpp"
#include "kirin/smd_validator.hpp"
#include "cgltf.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace kirin::model {
namespace {
namespace fs=std::filesystem;
using Vec3=std::array<double,3>;
using Mat4=std::array<double,16>;
constexpr std::uint64_t kMaxFile=256ULL*1024ULL*1024ULL;
constexpr std::uint64_t kMaxFloats=64ULL*1024ULL*1024ULL;
constexpr std::uint64_t kMaxSmdBytes=512ULL*1024ULL*1024ULL;
constexpr std::size_t kMaxBones=128,kMaxInfluences=8,kMaxTriangles=1'000'000;
constexpr cgltf_size kMaxTokens=1'000'000;

struct FileContext{fs::path source,root;std::string error;};
struct DataDeleter{void operator()(cgltf_data* p)const noexcept{if(p)cgltf_free(p);}};
struct Budget{std::uint64_t floats=0;};
struct Influence{std::uint32_t bone=0;float weight=0;};
struct Vertex{Vec3 position{},normal{};double u=0,v=0;std::vector<Influence> links;};

double& at(Mat4& m,std::size_t r,std::size_t c){return m[r*4+c];}
double at(const Mat4& m,std::size_t r,std::size_t c){return m[r*4+c];}
Mat4 identity(){Mat4 m{};at(m,0,0)=at(m,1,1)=at(m,2,2)=at(m,3,3)=1;return m;}
Mat4 multiply(const Mat4& a,const Mat4& b){
    Mat4 m{};
    for(std::size_t r=0;r<4;++r)for(std::size_t c=0;c<4;++c)
        for(std::size_t k=0;k<4;++k)at(m,r,c)+=at(a,r,k)*at(b,k,c);
    return m;
}
bool inverse_affine(const Mat4& m,Mat4& out){
    const double a=at(m,0,0),b=at(m,0,1),c=at(m,0,2);
    const double d=at(m,1,0),e=at(m,1,1),f=at(m,1,2);
    const double g=at(m,2,0),h=at(m,2,1),i=at(m,2,2);
    const double det=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if(!std::isfinite(det)||std::fabs(det)<1e-12)return false;
    const double q=1.0/det;out=identity();
    at(out,0,0)=(e*i-f*h)*q;at(out,0,1)=(c*h-b*i)*q;at(out,0,2)=(b*f-c*e)*q;
    at(out,1,0)=(f*g-d*i)*q;at(out,1,1)=(a*i-c*g)*q;at(out,1,2)=(c*d-a*f)*q;
    at(out,2,0)=(d*h-e*g)*q;at(out,2,1)=(b*g-a*h)*q;at(out,2,2)=(a*e-b*d)*q;
    for(std::size_t r=0;r<3;++r)for(std::size_t c2=0;c2<3;++c2)
        at(out,r,3)-=at(out,r,c2)*at(m,c2,3);
    return true;
}
bool normal_matrix(const Mat4& m,Mat4& out){
    Mat4 inv{};if(!inverse_affine(m,inv))return false;
    out=identity();
    for(std::size_t r=0;r<3;++r)for(std::size_t c=0;c<3;++c)at(out,r,c)=at(inv,c,r);
    return true;
}
Mat4 basis_matrix(){
    Mat4 m=identity();at(m,1,1)=0;at(m,1,2)=-1;at(m,2,1)=1;at(m,2,2)=0;return m;
}
Mat4 transpose_basis(const Mat4& m){
    Mat4 out=identity();
    for(std::size_t r=0;r<3;++r)for(std::size_t c=0;c<3;++c)at(out,r,c)=at(m,c,r);
    return out;
}
Mat4 world_matrix(const cgltf_node& node){
    cgltf_float raw[16]{};cgltf_node_transform_world(&node,raw);
    Mat4 m{};for(std::size_t r=0;r<4;++r)for(std::size_t c=0;c<4;++c)at(m,r,c)=raw[c*4+r];
    return m;
}
Vec3 transform_point(const Mat4& m,const Vec3& p){
    Vec3 out{};
    for(std::size_t r=0;r<3;++r){out[r]=at(m,r,3);for(std::size_t c=0;c<3;++c)out[r]+=at(m,r,c)*p[c];}
    return out;
}
Vec3 transform_vector(const Mat4& m,const Vec3& p){
    Vec3 out{};for(std::size_t r=0;r<3;++r)for(std::size_t c=0;c<3;++c)out[r]+=at(m,r,c)*p[c];return out;
}
Vec3 cross(const Vec3& a,const Vec3& b){
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
bool normalize(Vec3& v){
    const double n=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
    if(!std::isfinite(n)||n<1e-20)return false;
    const double q=1.0/std::sqrt(n);for(double& x:v)x*=q;return true;
}
bool to_euler(const Mat4& m,Vec3& t,Vec3& r){
    constexpr double eps=1e-4;t={at(m,0,3),at(m,1,3),at(m,2,3)};
    Vec3 col[3]={{at(m,0,0),at(m,1,0),at(m,2,0)},
                 {at(m,0,1),at(m,1,1),at(m,2,1)},
                 {at(m,0,2),at(m,1,2),at(m,2,2)}};
    for(const auto& v:col){
        const double len=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        if(!std::isfinite(len)||std::fabs(len-1)>eps)return false;
    }
    for(std::size_t a=0;a<3;++a)for(std::size_t b=a+1;b<3;++b)
        if(std::fabs(col[a][0]*col[b][0]+col[a][1]*col[b][1]+col[a][2]*col[b][2])>eps)return false;
    const double det=at(m,0,0)*(at(m,1,1)*at(m,2,2)-at(m,1,2)*at(m,2,1))
                    -at(m,0,1)*(at(m,1,0)*at(m,2,2)-at(m,1,2)*at(m,2,0))
                    +at(m,0,2)*(at(m,1,0)*at(m,2,1)-at(m,1,1)*at(m,2,0));
    if(std::fabs(det-1)>eps)return false;
    const double y=std::asin(std::clamp(-at(m,2,0),-1.0,1.0));
    double x=0,z=0;
    if(std::fabs(std::cos(y))>1e-7){x=std::atan2(at(m,2,1),at(m,2,2));z=std::atan2(at(m,1,0),at(m,0,0));}
    else x=std::atan2(-at(m,1,2),at(m,1,1));
    r={x,y,z};
    return std::all_of(t.begin(),t.end(),[](double v){return std::isfinite(v);})&&
           std::all_of(r.begin(),r.end(),[](double v){return std::isfinite(v);});
}
bool within(const fs::path& child,const fs::path& parent){
    const auto r=child.lexically_relative(parent);return !r.empty()&&!r.is_absolute()&&*r.begin()!="..";
}
cgltf_result safe_read(const cgltf_memory_options*,const cgltf_file_options* opts,
                       const char* path,cgltf_size* size,void** data){
    if(!opts||!path||!size||!data)return cgltf_result_invalid_options;
    auto* ctx=static_cast<FileContext*>(opts->user_data);if(!ctx)return cgltf_result_invalid_options;
    const cgltf_size expected=*size;*size=0;*data=nullptr;
    try{
        const std::string raw(path);
        const fs::path lexical=fs::absolute(fs::path(raw)).lexically_normal();
        const bool main=lexical==ctx->source;
        if(!main){
            const auto rel=lexical.lexically_relative(ctx->root);
            if(rel.empty()||rel.is_absolute()||*rel.begin()==".."){ctx->error="External buffer escapes model directory";return cgltf_result_io_error;}
            fs::path current=ctx->root;
            for(const auto& part:rel){
                if(part=="."||part.empty())continue;
                current/=part;std::error_code sec;const auto st=fs::symlink_status(current,sec);
                if(sec||fs::is_symlink(st)){ctx->error="External buffer uses symlink";return cgltf_result_io_error;}
            }
        }
        std::error_code ec;const fs::path canonical=fs::canonical(lexical,ec);
        if(ec||(!main&&!within(canonical,ctx->root))){ctx->error="External buffer cannot be resolved safely";return cgltf_result_io_error;}
        const auto st=fs::symlink_status(canonical,ec);
        if(ec||fs::is_symlink(st)||!fs::is_regular_file(st))return cgltf_result_io_error;
        const std::uintmax_t actual=fs::file_size(canonical,ec);
        if(ec||actual>kMaxFile)return cgltf_result_io_error;
        const std::uintmax_t wanted=main?actual:expected;
        if((!main&&expected==0)||actual<wanted||wanted==0||wanted>std::numeric_limits<std::size_t>::max()){
            ctx->error="Model buffer size invalid or truncated";return cgltf_result_data_too_short;
        }
        void* memory=std::malloc(static_cast<std::size_t>(wanted));if(!memory)return cgltf_result_out_of_memory;
        std::ifstream in(canonical,std::ios::binary);
        if(!in||!in.read(static_cast<char*>(memory),static_cast<std::streamsize>(wanted))){
            std::free(memory);ctx->error="Unable to read full model buffer";return cgltf_result_io_error;
        }
        *size=static_cast<cgltf_size>(wanted);*data=memory;return cgltf_result_success;
    }catch(const std::exception& e){ctx->error=e.what();return cgltf_result_io_error;}
    catch(...){ctx->error="Unknown buffer read error";return cgltf_result_io_error;}
}
void safe_release(const cgltf_memory_options*,const cgltf_file_options*,void* data){std::free(data);}
bool decode(const cgltf_accessor* a,cgltf_size components,Budget& budget,
            std::vector<float>& out,std::string& error){
    if(!a||a->count==0||cgltf_num_components(a->type)!=components){error="Missing or malformed accessor";return false;}
    if(a->count>8'000'000||a->count>std::numeric_limits<cgltf_size>::max()/components){error="Accessor exceeds size limit";return false;}
    const cgltf_size count=a->count*components;
    if(budget.floats>kMaxFloats-count){error="Decode float budget exceeded";return false;}
    budget.floats+=count;out.resize(static_cast<std::size_t>(count));
    if(cgltf_accessor_unpack_floats(a,out.data(),count)!=count){error="Accessor decode failed";out.clear();return false;}
    if(!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v);})){error="Accessor has non-finite values";out.clear();return false;}
    return true;
}
const cgltf_accessor* attr(const cgltf_primitive& p,cgltf_attribute_type type,cgltf_int index=-1){
    for(cgltf_size i=0;i<p.attributes_count;++i)if(p.attributes[i].type==type&&(index<0||p.attributes[i].index==index))return p.attributes[i].data;
    return nullptr;
}
std::size_t node_index(const cgltf_data& d,const cgltf_node* n){
    for(cgltf_size i=0;i<d.nodes_count;++i)if(&d.nodes[i]==n)return static_cast<std::size_t>(i);
    return static_cast<std::size_t>(d.nodes_count);
}
std::string bone_name(const char* raw,std::size_t i){
    std::string name;
    if(raw)for(unsigned char c:std::string(raw))name.push_back(c>=0x21&&c<=0x7e&&c!='"'&&c!='\\'?static_cast<char>(c):'_');
    if(name.empty())name="bone_"+std::to_string(i);
    if(name.size()>63)name.resize(63);return name;
}
std::string mat_name(const cgltf_material* m,std::size_t i){
    std::string name=(m&&m->name)?m->name:"";
    for(char& ch:name){const unsigned char c=static_cast<unsigned char>(ch);
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))ch='_';}
    while(!name.empty()&&name.front()=='.')name.erase(name.begin());
    if(name.empty()||name=="..")name="material_"+std::to_string(i);return name;
}

std::string material_key(const std::string& value) {
    std::string key=value;
    std::transform(key.begin(),key.end(),key.begin(),
        [](unsigned char ch){return static_cast<char>(std::tolower(ch));});
    return key;
}

std::vector<std::string> make_material_names(const cgltf_data& data) {
    const std::size_t count=std::max<std::size_t>(
        1,static_cast<std::size_t>(data.materials_count));
    std::vector<std::string> names;
    names.reserve(count);
    std::unordered_set<std::string> used;

    for(std::size_t index=0;index<count;++index) {
        std::string base=data.materials_count
            ?mat_name(&data.materials[index],index)
            :"material_0";
        while(!base.empty()&&base.back()=='.')base.pop_back();
        if(base.empty())base="material_"+std::to_string(index);
        if(base.size()>48)base.resize(48);

        std::string candidate=base;
        std::size_t suffix_index=1;
        while(!used.insert(material_key(candidate)).second) {
            const std::string suffix="_"+std::to_string(suffix_index++);
            candidate=base;
            if(candidate.size()+suffix.size()>48)
                candidate.resize(48-suffix.size());
            candidate+=suffix;
        }
        names.push_back(std::move(candidate));
    }
    return names;
}

bool valid_stem(const std::string& s){
    if(s.empty()||s.size()>48)return false;
    for(unsigned char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
bool write_qc(const fs::path& path,const std::string& name,std::string& error){
    const fs::path tmp(path.string()+".tmp");std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
    if(!out){error="Cannot open temporary QC";return false;}
    out.imbue(std::locale::classic());
    out<<"$modelname \"models/kirin/"<<name<<".mdl\"\n"
       <<"$body \"body\" \""<<name<<".smd\"\n"
       <<"$surfaceprop \"flesh\"\n"
       <<"$cdmaterials \"models/kirin\"\n"
       <<"$sequence \"idle\" \""<<name<<".smd\" fps 30\n";
    out.flush();if(!out){out.close();std::error_code ignored;fs::remove(tmp,ignored);error="QC write failed";return false;}
    out.close();
    std::error_code ec;const auto st=fs::symlink_status(path,ec);
    if(!ec&&fs::is_symlink(st)){fs::remove(tmp,ec);error="QC destination is a symlink";return false;}
    ec.clear();fs::rename(tmp,path,ec);
    if(ec){ec.clear();fs::remove(path,ec);ec.clear();fs::rename(tmp,path,ec);}
    if(ec){std::error_code ignored;fs::remove(tmp,ignored);error="Cannot install QC file";return false;}
    return true;
}
bool export_smd(const fs::path& source,const fs::path& temp,std::string& error){
    FileContext ctx;std::error_code ec;ctx.source=fs::canonical(source,ec);
    if(ec){error="Model path could not be canonicalized";return false;}
    ctx.root=ctx.source.parent_path();
    cgltf_options opts{};opts.file.read=safe_read;opts.file.release=safe_release;
    opts.file.user_data=&ctx;opts.json_token_count=kMaxTokens;
    cgltf_data* raw=nullptr;
    const auto parsed=cgltf_parse_file(&opts,ctx.source.string().c_str(),&raw);
    std::unique_ptr<cgltf_data,DataDeleter> data(raw);
    if(parsed!=cgltf_result_success||!data){error=ctx.error.empty()?"glTF parse failed":ctx.error;return false;}
    const auto loaded=cgltf_load_buffers(&opts,data.get(),ctx.source.string().c_str());
    if(loaded!=cgltf_result_success){error=ctx.error.empty()?"Buffer load failed":ctx.error;return false;}
    if(cgltf_validate(data.get())!=cgltf_result_success){error="Model binary payload failed validation";return false;}
    const auto source_material_names=make_material_names(*data);
    if(data->skins_count>1){error="SMD export supports only one skin";return false;}
    const cgltf_skin* skin=data->skins_count?&data->skins[0]:nullptr;
    bool bound=false;
    for(cgltf_size i=0;i<data->nodes_count;++i)if(data->nodes[i].skin){
        if(data->nodes[i].skin!=skin){error="Multiple skin bindings are unsupported";return false;}bound=true;
    }
    if(skin&&(!bound||!skin->joints_count||skin->joints_count>kMaxBones)){
        error="SMD export requires a bound skin with 1-128 joints";return false;
    }

    std::unordered_map<const cgltf_node*,std::uint32_t> bone_id;
    std::unordered_map<const cgltf_node*,cgltf_size> original_id;
    std::vector<const cgltf_node*> joints;
    std::vector<std::string> names;
    std::vector<std::int32_t> parents;
    if(skin){
        for(cgltf_size i=0;i<skin->joints_count;++i){
            const auto* n=skin->joints[i];
            if(!n||original_id.find(n)!=original_id.end()){error="Missing or duplicate joint";return false;}
            original_id.emplace(n,i);joints.push_back(n);
        }
        const auto depth=[](const cgltf_node* n){std::size_t d=0;for(auto* p=n->parent;p;p=p->parent)++d;return d;};
        std::stable_sort(joints.begin(),joints.end(),[&](const auto* a,const auto* b){return depth(a)<depth(b);});
        std::unordered_map<std::string,std::size_t> duplicates;
        for(std::size_t i=0;i<joints.size();++i){
            if(node_index(*data,joints[i])>=data->nodes_count){error="Joint not found in node table";return false;}
            bone_id.emplace(joints[i],static_cast<std::uint32_t>(i));
            std::string n=bone_name(joints[i]->name,i);
            if(duplicates[n]++){const std::string suffix="_"+std::to_string(i);if(n.size()+suffix.size()>63)n.resize(63-suffix.size());n+=suffix;}
            names.push_back(std::move(n));parents.push_back(-1);
        }
    }else{names.push_back("root");parents.push_back(-1);}

    std::vector<Mat4> worlds(data->nodes_count);
    for(cgltf_size i=0;i<data->nodes_count;++i)worlds[i]=world_matrix(data->nodes[i]);
    const Mat4 basis=basis_matrix(),basis_inv=transpose_basis(basis);
    std::vector<Mat4> bone_local(names.size(),identity());
    if(skin)for(std::size_t b=0;b<joints.size();++b){
        const cgltf_node* p=joints[b]->parent;
        while(p&&bone_id.find(p)==bone_id.end())p=p->parent;
        Mat4 local=worlds[node_index(*data,joints[b])];
        if(p){
            const auto pi=node_index(*data,p);Mat4 inv{};
            if(pi>=worlds.size()||!inverse_affine(worlds[pi],inv)){error="Bone parent transform is singular";return false;}
            local=multiply(inv,local);parents[b]=static_cast<std::int32_t>(bone_id[p]);
        }
        bone_local[b]=multiply(multiply(basis,local),basis_inv);
        Vec3 t{},r{};if(!to_euler(bone_local[b],t,r)){error="Bone scale/shear/reflection is unsupported by SMD";return false;}
    }

    Budget budget;std::vector<Mat4> skin_matrices(skin?skin->joints_count:0,identity());
    std::vector<Mat4> skin_normals(skin?skin->joints_count:0,identity());
    if(skin){
        std::vector<Mat4> inverse_bind(skin->joints_count,identity());
        if(skin->inverse_bind_matrices){
            std::vector<float> values;std::string why;
            if(!decode(skin->inverse_bind_matrices,16,budget,values,why)||
               skin->inverse_bind_matrices->count!=skin->joints_count){error=why.empty()?"Inverse bind count mismatch":why;return false;}
            for(cgltf_size j=0;j<skin->joints_count;++j)
                for(std::size_t r=0;r<4;++r)for(std::size_t c=0;c<4;++c)
                    at(inverse_bind[j],r,c)=values[static_cast<std::size_t>(j)*16+c*4+r];
        }
        for(cgltf_size j=0;j<skin->joints_count;++j){
            const auto ni=node_index(*data,skin->joints[j]);if(ni>=worlds.size()){error="Invalid joint node";return false;}
            skin_matrices[j]=multiply(worlds[ni],inverse_bind[j]);
            if(!normal_matrix(skin_matrices[j],skin_normals[j])){error="Singular skin matrix";return false;}
        }
    }

    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    if(!out){error="Cannot open temporary SMD";return false;}
    out.imbue(std::locale::classic());out<<std::fixed<<std::setprecision(6);
    out<<"version 1\nnodes\n";
    for(std::size_t i=0;i<names.size();++i)out<<i<<" \""<<names[i]<<"\" "<<parents[i]<<'\n';
    out<<"end\nskeleton\ntime 0\n";
    for(std::size_t i=0;i<bone_local.size();++i){
        Vec3 t{},r{};if(!to_euler(bone_local[i],t,r)){out.close();error="Bone Euler conversion failed";return false;}
        out<<i<<' '<<t[0]<<' '<<t[1]<<' '<<t[2]<<' '<<r[0]<<' '<<r[1]<<' '<<r[2]<<'\n';
    }
    out<<"end\ntriangles\n";
    std::size_t total_triangles=0;
    for(cgltf_size ni=0;ni<data->nodes_count;++ni){
        const auto& node=data->nodes[ni];if(!node.mesh)continue;
        for(cgltf_size pi=0;pi<node.mesh->primitives_count;++pi){
            const auto& p=node.mesh->primitives[pi];
            if(p.type!=cgltf_primitive_type_triangles&&p.type!=cgltf_primitive_type_triangle_strip&&p.type!=cgltf_primitive_type_triangle_fan){
                out.close();error="Only triangle, strip and fan primitives can be exported";return false;
            }
            if(p.targets_count){out.close();error="Morph target export is not implemented";return false;}
            const auto* pos=attr(p,cgltf_attribute_type_position);
            const auto* norm=attr(p,cgltf_attribute_type_normal);
            const auto* uv=attr(p,cgltf_attribute_type_texcoord,0);
            const auto* j0=attr(p,cgltf_attribute_type_joints,0);
            const auto* j1=attr(p,cgltf_attribute_type_joints,1);
            const auto* w0=attr(p,cgltf_attribute_type_weights,0);
            const auto* w1=attr(p,cgltf_attribute_type_weights,1);
            std::vector<float> positions,normals,uvs,jv0,jv1,wv0,wv1;std::string why;
            if(!decode(pos,3,budget,positions,why)||(norm&&!decode(norm,3,budget,normals,why))||
               (uv&&!decode(uv,2,budget,uvs,why))){out.close();error=why;return false;}
            const bool skinned=node.skin!=nullptr;
            if(skinned){
                if(node.skin!=skin||!j0||!w0||!decode(j0,4,budget,jv0,why)||!decode(w0,4,budget,wv0,why)||
                   (j1&&!decode(j1,4,budget,jv1,why))||(w1&&!decode(w1,4,budget,wv1,why))){
                    out.close();error=why.empty()?"Missing/invalid skin attributes":why;return false;
                }
            }else if(j0||j1||w0||w1){out.close();error="Skin attributes exist without skin binding";return false;}

            std::vector<std::uint32_t> indices;
            if(p.indices){
                std::vector<float> raw_indices;
                if(!decode(p.indices,1,budget,raw_indices,why)){out.close();error=why;return false;}
                for(float v:raw_indices){
                    if(v<0||std::floor(v)!=v||v>=static_cast<float>(pos->count)){out.close();error="Index out of POSITION bounds";return false;}
                    indices.push_back(static_cast<std::uint32_t>(v));
                }
            }else for(cgltf_size v=0;v<pos->count;++v)indices.push_back(static_cast<std::uint32_t>(v));
            if(indices.size()<3||(p.type==cgltf_primitive_type_triangles&&indices.size()%3)){
                out.close();error="Primitive triangle index count is invalid";return false;
            }
            const std::size_t triangles=p.type==cgltf_primitive_type_triangles?indices.size()/3:indices.size()-2;
            if(triangles>kMaxTriangles-total_triangles){out.close();error="SMD triangle limit exceeded";return false;}

            const Mat4 mesh_world=worlds[ni];Mat4 mesh_norm=identity();
            if(!skinned&&!normal_matrix(mesh_world,mesh_norm)){out.close();error="Static mesh matrix is singular";return false;}
            const std::size_t sets=j1?2:1;
            const std::vector<float>* joint_sets[]={&jv0,&jv1};
            const std::vector<float>* weight_sets[]={&wv0,&wv1};
            const auto make_vertex=[&](std::uint32_t idx,Vertex& vertex)->bool{
                const std::size_t v=idx;
                const Vec3 lp={positions[v*3],positions[v*3+1],positions[v*3+2]};
                const Vec3 ln=normals.empty()?Vec3{0,0,0}:Vec3{normals[v*3],normals[v*3+1],normals[v*3+2]};
                if(uv){vertex.u=uvs[v*2];vertex.v=uvs[v*2+1];}
                Vec3 mp{},mn{};
                if(!skinned){mp=transform_point(mesh_world,lp);if(!normals.empty())mn=transform_vector(mesh_norm,ln);}
                else{
                    double sum=0;
                    for(std::size_t set=0;set<sets;++set)for(std::size_t c=0;c<4;++c){
                        const std::size_t k=v*4+c;const float j=(*joint_sets[set])[k],w=(*weight_sets[set])[k];
                        if(w<=0)continue;
                        if(j<0||std::floor(j)!=j||j>=static_cast<float>(skin->joints_count)){error="Vertex joint is outside skin";return false;}
                        const auto original=static_cast<cgltf_size>(j);
                        const auto id=bone_id.find(skin->joints[original]);
                        if(id==bone_id.end()){error="Joint missing from exported skeleton";return false;}
                        vertex.links.push_back({id->second,w});sum+=w;
                        const Vec3 pnt=transform_point(skin_matrices[original],lp);
                        for(std::size_t axis=0;axis<3;++axis)mp[axis]+=pnt[axis]*w;
                        if(!normals.empty()){
                            const Vec3 nrm=transform_vector(skin_normals[original],ln);
                            for(std::size_t axis=0;axis<3;++axis)mn[axis]+=nrm[axis]*w;
                        }
                    }
                    if(vertex.links.empty()||vertex.links.size()>kMaxInfluences||!std::isfinite(sum)||sum<=0){
                        error="Vertex must have 1-8 skin influences";return false;
                    }
                    for(auto& link:vertex.links)link.weight=static_cast<float>(link.weight/sum);
                }
                vertex.position={
                    at(basis,0,0)*mp[0]+at(basis,0,1)*mp[1]+at(basis,0,2)*mp[2],
                    at(basis,1,0)*mp[0]+at(basis,1,1)*mp[1]+at(basis,1,2)*mp[2],
                    at(basis,2,0)*mp[0]+at(basis,2,1)*mp[1]+at(basis,2,2)*mp[2]};
                vertex.normal={
                    at(basis,0,0)*mn[0]+at(basis,0,1)*mn[1]+at(basis,0,2)*mn[2],
                    at(basis,1,0)*mn[0]+at(basis,1,1)*mn[1]+at(basis,1,2)*mn[2],
                    at(basis,2,0)*mn[0]+at(basis,2,1)*mn[1]+at(basis,2,2)*mn[2]};
                normalize(vertex.normal);
                return std::all_of(vertex.position.begin(),vertex.position.end(),[](double x){return std::isfinite(x);});
            };
            const std::size_t material_index=p.material
                ?static_cast<std::size_t>(p.material-data->materials):0;
            const std::string mat=material_index<source_material_names.size()
                ?source_material_names[material_index]:"material_0";
            const auto emit=[&](std::uint32_t ia,std::uint32_t ib,std::uint32_t ic)->bool{
                Vertex v[3];
                if(!make_vertex(ia,v[0])||!make_vertex(ib,v[1])||!make_vertex(ic,v[2]))return false;
                Vec3 ea{},eb{};
                for(std::size_t a=0;a<3;++a){ea[a]=v[1].position[a]-v[0].position[a];eb[a]=v[2].position[a]-v[0].position[a];}
                Vec3 face=cross(ea,eb);
                if(!normalize(face)){error="Degenerate triangle has no face normal";return false;}
                out<<mat<<'\n';
                for(auto& vertex:v){
                    if(!normalize(vertex.normal))vertex.normal=face;
                    out<<"0 "<<vertex.position[0]<<' '<<vertex.position[1]<<' '<<vertex.position[2]<<' '
                       <<vertex.normal[0]<<' '<<vertex.normal[1]<<' '<<vertex.normal[2]<<' '
                       <<vertex.u<<' '<<vertex.v<<' '<<vertex.links.size();
                    for(const auto& link:vertex.links)out<<' '<<link.bone<<' '<<link.weight;
                    out<<'\n';
                }
                const auto offset=out.tellp();
                if(!out||offset<0||static_cast<std::uint64_t>(offset)>kMaxSmdBytes){error="SMD output exceeds 512 MiB or write failed";return false;}
                return true;
            };
            if(p.type==cgltf_primitive_type_triangles){
                for(std::size_t i=0;i<indices.size();i+=3)if(!emit(indices[i],indices[i+1],indices[i+2])){out.close();return false;}
            }else if(p.type==cgltf_primitive_type_triangle_strip){
                for(std::size_t i=0;i+2<indices.size();++i){
                    const bool odd=(i&1U)!=0;
                    if(!emit(indices[i+(odd?1:0)],indices[i+(odd?0:1)],indices[i+2])){out.close();return false;}
                }
            }else{
                for(std::size_t i=1;i+1<indices.size();++i)if(!emit(indices[0],indices[i],indices[i+1])){out.close();return false;}
            }
            total_triangles+=triangles;
        }
    }
    if(!total_triangles){out.close();error="Model has no triangle geometry";return false;}
    out<<"end\n";out.flush();
    if(!out){out.close();error="Failed to finish SMD";return false;}
    out.close();return out.good();
}

bool install_output(const fs::path& temp,const fs::path& final,std::string& error){
    std::error_code ec;const auto st=fs::symlink_status(final,ec);
    if(!ec&&fs::is_symlink(st)){error="Output file is a symbolic link";return false;}
    ec.clear();fs::rename(temp,final,ec);
    if(ec){ec.clear();fs::remove(final,ec);ec.clear();fs::rename(temp,final,ec);}
    if(ec){error="Cannot install output file: "+final.string();return false;}
    return true;
}

std::string json_escape(const std::string& value) {
    std::string result;
    result.reserve(value.size()+8);
    static constexpr char hex[]="0123456789abcdef";
    for(unsigned char ch:value) {
        switch(ch) {
        case '"': result+="\\\""; break;
        case '\\': result+="\\\\"; break;
        case '\b': result+="\\b"; break;
        case '\f': result+="\\f"; break;
        case '\n': result+="\\n"; break;
        case '\r': result+="\\r"; break;
        case '\t': result+="\\t"; break;
        default:
            if(ch<0x20) {
                result+="\\u00";
                result.push_back(hex[(ch>>4)&15]);
                result.push_back(hex[ch&15]);
            } else result.push_back(static_cast<char>(ch));
        }
    }
    return result;
}

int hex_value(char ch) {
    if(ch>='0'&&ch<='9') return ch-'0';
    if(ch>='a'&&ch<='f') return ch-'a'+10;
    if(ch>='A'&&ch<='F') return ch-'A'+10;
    return -1;
}

bool decode_texture_uri(const std::string& uri,std::string& decoded) {
    decoded.clear();
    if(uri.empty()||uri.front()=='/'||uri.find('\\')!=std::string::npos||
       uri.find(':')!=std::string::npos||uri.find('?')!=std::string::npos||
       uri.find('#')!=std::string::npos) return false;

    for(std::size_t i=0;i<uri.size();++i) {
        const unsigned char ch=static_cast<unsigned char>(uri[i]);
        if(ch=='%') {
            if(i+2>=uri.size()) return false;
            const int high=hex_value(uri[i+1]),low=hex_value(uri[i+2]);
            if(high<0||low<0) return false;
            const char value=static_cast<char>((high<<4)|low);
            if(value=='/'||value=='\\'||value==':'||
               static_cast<unsigned char>(value)<0x20) return false;
            decoded.push_back(value);
            i+=2;
        } else {
            if(ch<0x20) return false;
            decoded.push_back(static_cast<char>(ch));
        }
    }

    const fs::path relative(decoded);
    if(relative.empty()||relative.is_absolute()||relative.has_root_name()||
       relative.has_root_directory()) return false;
    for(const auto& component:relative) {
        if(component.empty()||component=="."||component=="..") return false;
    }
    return true;
}

enum class TexturePathState { Safe, Missing, Rejected };

TexturePathState inspect_texture_path(const fs::path& root,const std::string& uri) {
    std::string decoded;
    if(!decode_texture_uri(uri,decoded)) return TexturePathState::Rejected;
    const fs::path relative(decoded);
    const fs::path lexical=(root/relative).lexically_normal();
    if(!within(lexical,root)) return TexturePathState::Rejected;

    fs::path current=root;
    std::error_code ec;
    for(const auto& component:relative) {
        current/=component;
        const auto status=fs::symlink_status(current,ec);
        if(ec) {
            if(ec==std::errc::no_such_file_or_directory) return TexturePathState::Missing;
            return TexturePathState::Rejected;
        }
        if(fs::is_symlink(status)) return TexturePathState::Rejected;
    }

    const fs::path canonical=fs::canonical(lexical,ec);
    if(ec) {
        return ec==std::errc::no_such_file_or_directory
            ? TexturePathState::Missing : TexturePathState::Rejected;
    }
    if(!within(canonical,root)) return TexturePathState::Rejected;
    const auto status=fs::symlink_status(canonical,ec);
    if(ec) return TexturePathState::Missing;
    if(fs::is_symlink(status)||!fs::is_regular_file(status))
        return TexturePathState::Rejected;
    return TexturePathState::Safe;
}

const cgltf_image* texture_image(const cgltf_texture& texture) {
    if(texture.image) return texture.image;
    if(texture.has_basisu&&texture.basisu_image) return texture.basisu_image;
    if(texture.has_webp&&texture.webp_image) return texture.webp_image;
    return nullptr;
}

bool write_material_number(std::ostream& output,cgltf_float value,std::string& error) {
    if(!std::isfinite(static_cast<double>(value))) {
        error="Material manifest encountered a non-finite value";
        return false;
    }
    output<<value;
    return static_cast<bool>(output);
}

bool write_texture_view(std::ostream& output,const char* key,
                        const cgltf_texture_view& view,const fs::path& root,
                        std::string& error) {
    output<<"      \""<<key<<"\": ";
    if(view.texture==nullptr) {
        output<<"null";
        return true;
    }

    const cgltf_texture& texture=*view.texture;
    const cgltf_image* image=texture_image(texture);
    if(image==nullptr) {
        output<<"null";
        return true;
    }

    output<<"{";
    output<<"\"texture_name\":";
    if(texture.name) output<<"\""<<json_escape(texture.name)<<"\"";
    else output<<"null";
    output<<",\"image_name\":";
    if(image->name) output<<"\""<<json_escape(image->name)<<"\"";
    else output<<"null";

    std::string mime=image->mime_type?image->mime_type:"";
    output<<",\"source\":";
    if(image->uri&&std::string(image->uri).rfind("data:",0)==0) {
        output<<"\"embedded_data_uri\",\"uri\":null";
        if(mime.empty()) {
            const std::string uri=image->uri;
            const auto semicolon=uri.find(';');
            const auto comma=uri.find(',');
            if(semicolon!=std::string::npos&&comma!=std::string::npos&&semicolon<comma)
                mime=uri.substr(5,semicolon-5);
        }
    } else if(image->buffer_view&&(!image->uri||image->uri[0]=='\0')) {
        output<<"\"embedded_buffer_view\",\"uri\":null";
    } else if(image->uri) {
        const std::string uri=image->uri;
        const auto state=inspect_texture_path(root,uri);
        if(state==TexturePathState::Safe) output<<"\"external_local\"";
        else if(state==TexturePathState::Missing) output<<"\"external_missing\"";
        else output<<"\"rejected_path\"";
        if(state==TexturePathState::Rejected) output<<",\"uri\":null";
        else output<<",\"uri\":\""<<json_escape(uri)<<"\"";
    } else {
        output<<"\"unresolved\",\"uri\":null";
    }

    output<<",\"mime_type\":";
    if(!mime.empty()) output<<"\""<<json_escape(mime)<<"\"";
    else output<<"null";
    output<<",\"texcoord\":"<<view.texcoord<<",\"scale\":";
    if(!write_material_number(output,view.scale,error)) return false;
    output<<",\"transform\":";
    if(view.has_transform) {
        output<<"{\"offset\":[";
        if(!write_material_number(output,view.transform.offset[0],error)) return false;
        output<<",";
        if(!write_material_number(output,view.transform.offset[1],error)) return false;
        output<<"],\"rotation\":";
        if(!write_material_number(output,view.transform.rotation,error)) return false;
        output<<",\"scale\":[";
        if(!write_material_number(output,view.transform.scale[0],error)) return false;
        output<<",";
        if(!write_material_number(output,view.transform.scale[1],error)) return false;
        output<<"]";
        if(view.transform.has_texcoord)
            output<<",\"texcoord\":"<<view.transform.texcoord;
        output<<"}";
    } else {
        output<<"null";
    }
    output<<",\"sampler\":";
    if(texture.sampler) {
        output<<"{\"mag_filter\":"<<static_cast<int>(texture.sampler->mag_filter)
              <<",\"min_filter\":"<<static_cast<int>(texture.sampler->min_filter)
              <<",\"wrap_s\":"<<static_cast<int>(texture.sampler->wrap_s)
              <<",\"wrap_t\":"<<static_cast<int>(texture.sampler->wrap_t)<<"}";
    } else {
        output<<"null";
    }
    output<<"}";
    return static_cast<bool>(output);
}


bool has_usable_texture(const cgltf_texture_view& view,const fs::path& root) {
    if(view.texture==nullptr)return false;
    const cgltf_image* image=texture_image(*view.texture);
    if(image==nullptr||image->uri==nullptr)return false;
    if(std::string(image->uri).rfind("data:",0)==0)return false;
    return inspect_texture_path(root,image->uri)==TexturePathState::Safe;
}

bool has_emissive_factor(const cgltf_material& material) {
    for(std::size_t index=0;index<3;++index) {
        if(material.emissive_factor[index]>0.000001F)return true;
    }
    return false;
}

bool write_vmt_template(const fs::path& directory,const std::string& name,
                        const cgltf_material& material,const fs::path& source_root,
                        std::string& error) {
    const fs::path final=directory/(name+".vmt");
    const fs::path temporary(final.string()+".tmp");
    const bool base_available=material.has_pbr_metallic_roughness&&
        has_usable_texture(material.pbr_metallic_roughness.base_color_texture,source_root);
    const bool normal_available=has_usable_texture(material.normal_texture,source_root);

    std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
    if(!output) {
        error="Cannot open temporary VMT file: "+temporary.string();
        return false;
    }
    output.imbue(std::locale::classic());
    output<<std::fixed<<std::setprecision(6);
    output<<(material.unlit?"UnlitGeneric":"VertexLitGeneric")<<"\n{\n";
    output<<"    \"$basetexture\" \""
          <<(base_available?"models/kirin/"+name+"_base":"vgui/white")<<"\"\n";
    output<<"    \"$surfaceprop\" \"flesh\"\n";
    if(normal_available)
        output<<"    \"$bumpmap\" \"models/kirin/"<<name<<"_normal\"\n";

    if(material.alpha_mode==cgltf_alpha_mode_mask) {
        output<<"    \"$alphatest\" \"1\"\n";
        output<<"    \"$alphatestreference\" \""<<material.alpha_cutoff<<"\"\n";
    } else if(material.alpha_mode==cgltf_alpha_mode_blend) {
        output<<"    \"$translucent\" \"1\"\n";
    }
    if(material.double_sided)output<<"    \"$nocull\" \"1\"\n";
    if(has_emissive_factor(material))output<<"    \"$selfillum\" \"1\"\n";

    const cgltf_float default_color[4]={1.0F,1.0F,1.0F,1.0F};
    const auto& pbr=material.pbr_metallic_roughness;
    const cgltf_float* color=material.has_pbr_metallic_roughness
        ?pbr.base_color_factor:default_color;
    const cgltf_float metallic=material.has_pbr_metallic_roughness?pbr.metallic_factor:1.0F;
    const cgltf_float roughness=material.has_pbr_metallic_roughness?pbr.roughness_factor:1.0F;
    output<<"    // Source VMT template; glTF PBR is preserved as metadata, not converted 1:1.\n";
    output<<"    // base_color_factor ["<<color[0]<<" "<<color[1]<<" "<<color[2]<<" "<<color[3]<<"]\n";
    output<<"    // metallic_factor "<<metallic<<"\n";
    output<<"    // roughness_factor "<<roughness<<"\n";
    output<<"    // emissive_factor ["<<material.emissive_factor[0]<<" "
          <<material.emissive_factor[1]<<" "<<material.emissive_factor[2]<<"]\n";
    output<<"}\n";
    output.flush();
    if(!output) {
        output.close();
        std::error_code ignored;fs::remove(temporary,ignored);
        error="Failed while writing VMT file: "+final.string();
        return false;
    }
    output.close();
    if(!output) {
        std::error_code ignored;fs::remove(temporary,ignored);
        error="Could not close VMT file: "+final.string();
        return false;
    }
    if(!install_output(temporary,final,error)) {
        std::error_code ignored;fs::remove(temporary,ignored);
        return false;
    }
    return true;
}

bool install_directory_transactionally(const fs::path& staged,const fs::path& destination,
                                       std::string& error) {
    std::error_code ec;
    const auto staged_status=fs::symlink_status(staged,ec);
    if(ec||fs::is_symlink(staged_status)||!fs::is_directory(staged_status)) {
        error="Material staging directory is missing or invalid";
        return false;
    }

    bool had_destination=false;
    ec.clear();
    const auto destination_status=fs::symlink_status(destination,ec);
    if(!ec&&fs::exists(destination_status)) {
        if(fs::is_symlink(destination_status)||!fs::is_directory(destination_status)) {
            error="Existing materials output must be a regular directory";
            return false;
        }
        had_destination=true;
    } else if(ec&&ec!=std::errc::no_such_file_or_directory) {
        error="Cannot inspect existing materials output: "+ec.message();
        return false;
    }

    const fs::path backup=destination.parent_path()/
        (destination.filename().string()+".backup");
    ec.clear();
    const auto backup_status=fs::symlink_status(backup,ec);
    if(!ec&&fs::exists(backup_status)) {
        error="A previous materials backup exists; inspect it before retrying";
        return false;
    }
    if(ec&&ec!=std::errc::no_such_file_or_directory) {
        error="Cannot inspect materials backup path: "+ec.message();
        return false;
    }

    if(had_destination) {
        ec.clear();fs::rename(destination,backup,ec);
        if(ec) {
            error="Cannot stage existing materials directory: "+ec.message();
            return false;
        }
    }

    ec.clear();fs::rename(staged,destination,ec);
    if(ec) {
        const std::string install_error=ec.message();
        if(had_destination) {
            std::error_code rollback;
            fs::rename(backup,destination,rollback);
            if(rollback)
                error="Material installation failed ("+install_error+
                      ") and previous directory rollback failed ("+rollback.message()+")";
            else
                error="Material installation failed; previous directory restored: "+install_error;
        } else {
            error="Cannot install materials directory: "+install_error;
        }
        return false;
    }

    if(had_destination) {
        ec.clear();fs::remove_all(backup,ec);
        if(ec) {
            std::error_code remove_new,rollback;
            fs::remove_all(destination,remove_new);
            fs::rename(backup,destination,rollback);
            error="Could not remove old materials backup; new directory was rolled back";
            if(remove_new||rollback)error+=" but rollback is incomplete";
            return false;
        }
    }
    return true;
}

bool write_material_manifest(const fs::path& model_file,const fs::path& output_file,
                             const fs::path& material_stage,std::string& error) {
    FileContext context;
    std::error_code ec;
    context.source=fs::canonical(model_file,ec);
    if(ec) {
        error="Cannot resolve model file for material manifest";
        return false;
    }
    context.root=context.source.parent_path();

    cgltf_options options{};
    options.file.read=safe_read;
    options.file.release=safe_release;
    options.file.user_data=&context;
    options.json_token_count=kMaxTokens;

    cgltf_data* raw=nullptr;
    const auto parsed=cgltf_parse_file(&options,context.source.string().c_str(),&raw);
    std::unique_ptr<cgltf_data,DataDeleter> data(raw);
    if(parsed!=cgltf_result_success||!data) {
        error=context.error.empty()?"Could not parse model materials":context.error;
        return false;
    }
    const auto loaded=cgltf_load_buffers(&options,data.get(),context.source.string().c_str());
    if(loaded!=cgltf_result_success) {
        error=context.error.empty()?"Could not load model buffers for material manifest":context.error;
        return false;
    }
    if(cgltf_validate(data.get())!=cgltf_result_success) {
        error="Model failed glTF validation while writing material manifest";
        return false;
    }

    const auto exported_material_names=make_material_names(*data);
    std::error_code stage_error;
    const auto stage_status=fs::symlink_status(material_stage,stage_error);
    if(!stage_error&&fs::exists(stage_status)) {
        error="Material staging directory already exists";
        return false;
    }
    if(stage_error&&stage_error!=std::errc::no_such_file_or_directory) {
        error="Cannot inspect material staging directory: "+stage_error.message();
        return false;
    }
    stage_error.clear();
    const fs::path vmt_directory=material_stage/"models"/"kirin";
    fs::create_directories(vmt_directory,stage_error);
    if(stage_error) {
        error="Cannot create VMT staging directory: "+stage_error.message();
        return false;
    }

    const fs::path temporary(output_file.string()+".tmp");
    std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
    if(!output) {
        error="Cannot open temporary material manifest";
        return false;
    }
    output.imbue(std::locale::classic());
    output<<std::setprecision(9);
    output<<"{\n  \"schema_version\": 1,\n  \"source_format\":\""
          <<(data->file_type==cgltf_file_type_glb?"glb":"gltf")
          <<"\",\n  \"source_file\":\""<<json_escape(context.source.filename().generic_string())
          <<"\",\n  \"materials\": [";

    const cgltf_size material_count=static_cast<cgltf_size>(exported_material_names.size());
    const cgltf_material default_material{};
    for(cgltf_size index=0;index<material_count;++index) {
        const cgltf_material& material=data->materials_count
            ?data->materials[index]:default_material;
        const std::string& material_name=exported_material_names[index];
        if(index) output<<",";
        output<<"\n    {\n      \"index\": "<<index
              <<",\n      \"name\":\""<<json_escape(material_name)<<"\""
              <<",\n      \"vmt_file\":\"materials/models/kirin/"
              <<json_escape(material_name)<<".vmt\"";

        const auto& pbr=material.pbr_metallic_roughness;
        const cgltf_float default_color[4]={1.0F,1.0F,1.0F,1.0F};
        const cgltf_float* base_color=material.has_pbr_metallic_roughness
            ? pbr.base_color_factor : default_color;
        const cgltf_float metallic=material.has_pbr_metallic_roughness?pbr.metallic_factor:1.0F;
        const cgltf_float roughness=material.has_pbr_metallic_roughness?pbr.roughness_factor:1.0F;

        output<<",\n      \"workflow\":\""
              <<(material.unlit?"unlit":
                 material.has_pbr_specular_glossiness?"specular_glossiness":
                 material.has_pbr_metallic_roughness?"metallic_roughness":"default")<<"\"";
        output<<",\n      \"base_color_factor\":[";
        for(std::size_t channel=0;channel<4;++channel) {
            if(channel) output<<",";
            if(!write_material_number(output,base_color[channel],error)) {
                output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
            }
        }
        output<<"],\n      \"metallic_factor\":";
        if(!write_material_number(output,metallic,error)) {
            output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
        }
        output<<",\n      \"roughness_factor\":";
        if(!write_material_number(output,roughness,error)) {
            output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
        }
        output<<",\n      \"emissive_factor\":[";
        for(std::size_t channel=0;channel<3;++channel) {
            if(channel) output<<",";
            if(!write_material_number(output,material.emissive_factor[channel],error)) {
                output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
            }
        }
        output<<"],\n      \"alpha_mode\":\""
              <<(material.alpha_mode==cgltf_alpha_mode_mask?"MASK":
                 material.alpha_mode==cgltf_alpha_mode_blend?"BLEND":"OPAQUE")<<"\""
              <<",\n      \"alpha_cutoff\":";
        if(!write_material_number(output,material.alpha_cutoff,error)) {
            output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
        }
        output<<",\n      \"double_sided\":"<<(material.double_sided?"true":"false")
              <<",\n      \"unlit\":"<<(material.unlit?"true":"false");

        const bool base_available=material.has_pbr_metallic_roughness&&
            has_usable_texture(pbr.base_color_texture,context.root);
        const bool normal_available=has_usable_texture(material.normal_texture,context.root);
        output<<",\n      \"texture_outputs\":{\"base_color\":";
        if(base_available)output<<"\"models/kirin/"<<json_escape(material_name)<<"_base\"";
        else output<<"null";
        output<<",\"normal\":";
        if(normal_available)output<<"\"models/kirin/"<<json_escape(material_name)<<"_normal\"";
        else output<<"null";
        output<<"}";
        if(!write_vmt_template(vmt_directory,material_name,material,context.root,error)) {
            output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
        }
        output<<",\n      \"textures\":{\n";

        bool ok=true;
        if(material.has_pbr_metallic_roughness) {
            ok=write_texture_view(output,"base_color",pbr.base_color_texture,context.root,error);
            output<<",\n";
            if(ok) ok=write_texture_view(output,"metallic_roughness",pbr.metallic_roughness_texture,context.root,error);
        } else {
            output<<"      \"base_color\":null,\n      \"metallic_roughness\":null";
        }
        output<<",\n";
        if(ok) ok=write_texture_view(output,"normal",material.normal_texture,context.root,error);
        output<<",\n";
        if(ok) ok=write_texture_view(output,"occlusion",material.occlusion_texture,context.root,error);
        output<<",\n";
        if(ok) ok=write_texture_view(output,"emissive",material.emissive_texture,context.root,error);
        if(material.has_pbr_specular_glossiness) {
            output<<",\n";
            if(ok) ok=write_texture_view(output,"diffuse",material.pbr_specular_glossiness.diffuse_texture,context.root,error);
            output<<",\n";
            if(ok) ok=write_texture_view(output,"specular_glossiness",material.pbr_specular_glossiness.specular_glossiness_texture,context.root,error);
        }
        output<<"\n      }\n    }";
        if(!ok) {
            output.close();std::error_code ignored;fs::remove(temporary,ignored);return false;
        }
    }
    output<<"\n  ]\n}\n";
    output.flush();
    if(!output) {
        output.close();std::error_code ignored;fs::remove(temporary,ignored);
        error="Failed while writing material manifest";
        return false;
    }
    output.close();
    if(!output) {
        std::error_code ignored;fs::remove(temporary,ignored);
        error="Could not close material manifest";
        return false;
    }
    if(!install_output(temporary,output_file,error)) {
        std::error_code ignored;fs::remove(temporary,ignored);
        return false;
    }
    return true;
}

} // namespace

ExportStatus export_source_files(const fs::path& model_file,const fs::path& output_directory,
                                 const std::string& model_name,std::string& error){
    error.clear();
    if(!valid_stem(model_name)){error="Model name must use lowercase letters, digits, underscores or hyphens (1-48 chars)";return ExportStatus::UnsupportedModel;}
    const Report checked=inspect(model_file);
    if(!checked.valid()){
        for(const auto& issue:checked.issues)if(issue.severity==Severity::Error){error=issue.code+": "+issue.message;break;}
        if(error.empty())error="Model validation failed";
        return ExportStatus::InvalidModel;
    }
    if(checked.skin_count>1||checked.joint_count>kMaxBones){error="SMD export supports one skin and up to 128 bones";return ExportStatus::UnsupportedModel;}
    try{
        std::error_code ec;const auto dst_status=fs::symlink_status(output_directory,ec);
        if(!ec&&fs::is_symlink(dst_status)){error="Output directory cannot be a symlink";return ExportStatus::IoError;}
        ec.clear();fs::create_directories(output_directory,ec);
        if(ec||!fs::is_directory(output_directory)){error="Cannot create output directory";return ExportStatus::IoError;}
        const fs::path smd=output_directory/(model_name+".smd"),qc=output_directory/(model_name+".qc");
        const fs::path manifest=output_directory/"materials.json";
        const fs::path materials=output_directory/"materials";
        const fs::path materials_tmp=output_directory/"materials.tmp";
        const fs::path smd_tmp(smd.string()+".tmp"),qc_tmp(qc.string()+".tmp");
        const fs::path manifest_tmp(manifest.string()+".tmp");
        for(const auto& p:{smd,qc,manifest,materials,materials_tmp,smd_tmp,qc_tmp,manifest_tmp}){
            const auto st=fs::symlink_status(p,ec);
            if(!ec&&fs::is_symlink(st)){error="Output path is a symlink: "+p.string();return ExportStatus::IoError;}
            ec.clear();
        }
        if(!export_smd(model_file,smd_tmp,error)){fs::remove(smd_tmp,ec);return ExportStatus::UnsupportedModel;}
        const auto smd_report=kirin::source::validate_smd_file(smd_tmp);
        if(!smd_report.valid) {
            error="Generated SMD failed structural validation: "+smd_report.message;
            fs::remove(smd_tmp,ec);
            return ExportStatus::UnsupportedModel;
        }
        if(!write_qc(qc_tmp,model_name,error)){fs::remove(smd_tmp,ec);return ExportStatus::IoError;}
        if(!write_material_manifest(model_file,manifest_tmp,materials_tmp,error)){
            fs::remove(smd_tmp,ec);
            fs::remove(qc_tmp,ec);
            fs::remove(manifest_tmp,ec);
            fs::remove_all(materials_tmp,ec);
            return ExportStatus::IoError;
        }
        if(!install_output(smd_tmp,smd,error)){
            fs::remove(smd_tmp,ec);fs::remove(qc_tmp,ec);fs::remove(manifest_tmp,ec);
            fs::remove_all(materials_tmp,ec);return ExportStatus::IoError;
        }
        if(!install_output(qc_tmp,qc,error)){
            fs::remove(qc_tmp,ec);fs::remove(smd,ec);fs::remove(manifest_tmp,ec);
            fs::remove_all(materials_tmp,ec);return ExportStatus::IoError;
        }
        if(!install_output(manifest_tmp,manifest,error)){
            fs::remove(manifest_tmp,ec);fs::remove(smd,ec);fs::remove(qc,ec);
            fs::remove_all(materials_tmp,ec);return ExportStatus::IoError;
        }
        if(!install_directory_transactionally(materials_tmp,materials,error)){
            fs::remove(smd,ec);fs::remove(qc,ec);fs::remove(manifest,ec);
            fs::remove_all(materials_tmp,ec);return ExportStatus::IoError;
        }
        return ExportStatus::Success;
    }catch(const fs::filesystem_error& e){error=e.what();return ExportStatus::IoError;}
     catch(const std::exception& e){error=e.what();return ExportStatus::IoError;}
     catch(...){error="Unknown model export failure";return ExportStatus::IoError;}
}
} // namespace kirin::model
