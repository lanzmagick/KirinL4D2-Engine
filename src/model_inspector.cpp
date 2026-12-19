#include "kirin/model_inspector.hpp"
#include "cgltf.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <system_error>
#include <vector>

namespace kirin::model {
namespace {
namespace fs=std::filesystem;
constexpr std::uint64_t kMaxFile=256ULL*1024ULL*1024ULL;
constexpr std::uint64_t kMaxBuffers=256ULL*1024ULL*1024ULL;
constexpr std::size_t kMaxVertices=8'000'000;
constexpr std::uint64_t kMaxDecodedFloats=64ULL*1024ULL*1024ULL;
constexpr cgltf_size kMaxTokens=1'000'000;

struct FileContext { fs::path source; fs::path root; std::string error; };
struct DecodeBudget { std::uint64_t floats=0; };

void issue(Report& r,Severity s,const char* code,const std::string& message) {
    r.issues.push_back({s,code,message});
}
const char* result_text(cgltf_result r) noexcept {
    switch(r) {
    case cgltf_result_success:return "success";
    case cgltf_result_data_too_short:return "model or buffer data is truncated";
    case cgltf_result_unknown_format:return "unsupported glTF buffer URI or format";
    case cgltf_result_invalid_json:return "invalid JSON document";
    case cgltf_result_invalid_gltf:return "invalid glTF structure";
    case cgltf_result_invalid_options:return "invalid parser options";
    case cgltf_result_file_not_found:return "model or external buffer file was not found";
    case cgltf_result_io_error:return "model or buffer file could not be read";
    case cgltf_result_out_of_memory:return "parser ran out of memory";
    case cgltf_result_legacy_gltf:return "glTF 1.0 is not supported";
    default:return "unknown glTF parser error";
    }
}
bool inside(const fs::path& child,const fs::path& parent) {
    const auto rel=child.lexically_relative(parent);
    return !rel.empty()&&!rel.is_absolute()&&*rel.begin()!="..";
}
bool contains_symlink(const fs::path& candidate,const fs::path& root) {
    const auto rel=candidate.lexically_relative(root);
    if(rel.empty()||rel.is_absolute())return true;
    fs::path current=root;
    for(const auto& part:rel) {
        if(part=="."||part.empty())continue;
        if(part=="..")return true;
        current/=part;
        std::error_code ec;
        const auto st=fs::symlink_status(current,ec);
        if(ec||fs::is_symlink(st))return true;
    }
    return false;
}

// cgltf calls this for the main document and external buffer files.
cgltf_result safe_file_read(const cgltf_memory_options*,const cgltf_file_options* options,
                            const char* path,cgltf_size* size,void** data) {
    if(!options||!path||!size||!data)return cgltf_result_invalid_options;
    auto* ctx=static_cast<FileContext*>(options->user_data);
    if(!ctx)return cgltf_result_invalid_options;
    const cgltf_size expected=*size;
    *size=0;*data=nullptr;
    try {
        const std::string input(path);
        const fs::path lexical=fs::absolute(fs::path(input)).lexically_normal();
        const bool main_file=(lexical==ctx->source);
        if(!main_file&&input.find('\\')!=std::string::npos) {
            ctx->error="Backslash is not allowed in external buffer paths";
            return cgltf_result_io_error;
        }
        if(!main_file&&(!inside(lexical,ctx->root)||contains_symlink(lexical,ctx->root))) {
            ctx->error="External buffer escapes the model folder or uses a symlink";
            return cgltf_result_io_error;
        }
        std::error_code ec;
        const fs::path canonical=fs::canonical(lexical,ec);
        if(ec||(!main_file&&!inside(canonical,ctx->root))) {
            ctx->error="External buffer path cannot be resolved safely";
            return cgltf_result_io_error;
        }
        const auto st=fs::symlink_status(canonical,ec);
        if(ec||fs::is_symlink(st)||!fs::is_regular_file(st)) {
            ctx->error="Model buffers must be regular non-symlink files";
            return cgltf_result_io_error;
        }
        const std::uintmax_t actual=fs::file_size(canonical,ec);
        if(ec||actual>kMaxFile) {
            ctx->error="Model or external buffer exceeds the 256 MiB file limit";
            return cgltf_result_io_error;
        }
        const std::uintmax_t wanted=main_file?actual:static_cast<std::uintmax_t>(expected);
        if(!main_file&&expected==0)return cgltf_result_invalid_gltf;
        if(actual<wanted)return cgltf_result_data_too_short;
        if(wanted==0||wanted>std::numeric_limits<std::size_t>::max()||
           wanted>static_cast<std::uintmax_t>(std::numeric_limits<cgltf_size>::max()))
            return cgltf_result_io_error;
        void* bytes=std::malloc(static_cast<std::size_t>(wanted));
        if(!bytes)return cgltf_result_out_of_memory;
        std::ifstream stream(canonical,std::ios::binary);
        if(!stream||!stream.read(static_cast<char*>(bytes),static_cast<std::streamsize>(wanted))) {
            std::free(bytes);ctx->error="Could not read the complete model buffer";
            return cgltf_result_io_error;
        }
        *size=static_cast<cgltf_size>(wanted);*data=bytes;
        return cgltf_result_success;
    } catch(const std::bad_alloc&) { return cgltf_result_out_of_memory; }
      catch(const std::exception& e) { ctx->error=e.what();return cgltf_result_io_error; }
      catch(...) { ctx->error="Unknown file callback failure";return cgltf_result_io_error; }
}
void safe_file_release(const cgltf_memory_options*,const cgltf_file_options*,void* data) {
    std::free(data);
}
struct DataDeleter {
    void operator()(cgltf_data* data) const noexcept { if(data)cgltf_free(data); }
};
template<class T> bool add_checked(T a,T b,T& out) noexcept {
    if(b>std::numeric_limits<T>::max()-a)return false;
    out=a+b;return true;
}
void add_count(Report& r,std::size_t& target,std::size_t amount,const char* code) {
    std::size_t result=0;
    if(!add_checked(target,amount,result))issue(r,Severity::Error,code,"Model statistic overflow");
    else target=result;
}
bool unpack(const cgltf_accessor* a,cgltf_size components,DecodeBudget& budget,
            std::vector<float>& out,std::string& error) {
    if(!a||!a->count||cgltf_num_components(a->type)!=components) {
        error="Accessor is missing, empty, or has an unexpected component count";return false;
    }
    if(a->count>kMaxVertices||a->count>std::numeric_limits<cgltf_size>::max()/components) {
        error="Accessor element count exceeds the supported limit";return false;
    }
    const cgltf_size count=a->count*components;
    if(count>std::numeric_limits<std::size_t>::max()||budget.floats>kMaxDecodedFloats-count) {
        error="Decoded model data exceeds the 256 MiB float budget";return false;
    }
    budget.floats+=count;
    out.resize(static_cast<std::size_t>(count));
    if(cgltf_accessor_unpack_floats(a,out.data(),count)!=count) {
        error="Accessor payload could not be decoded completely";out.clear();return false;
    }
    return true;
}
const cgltf_accessor* attr(const cgltf_primitive& p,cgltf_attribute_type type,cgltf_int index=-1) {
    for(cgltf_size i=0;i<p.attributes_count;++i)
        if(p.attributes[i].type==type&&(index<0||p.attributes[i].index==index))
            return p.attributes[i].data;
    return nullptr;
}
bool finite_values(const std::vector<float>& v) {
    return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);});
}
bool valid_normal(const cgltf_accessor& a) {
    return a.type==cgltf_type_vec3&&
      ((a.component_type==cgltf_component_type_r_32f&&!a.normalized)||
       (a.normalized&&(a.component_type==cgltf_component_type_r_8||
                       a.component_type==cgltf_component_type_r_16)));
}
bool valid_uv(const cgltf_accessor& a) {
    return a.type==cgltf_type_vec2&&
      ((a.component_type==cgltf_component_type_r_32f&&!a.normalized)||
       (a.normalized&&(a.component_type==cgltf_component_type_r_8u||
                       a.component_type==cgltf_component_type_r_16u)));
}
bool valid_joints(const cgltf_accessor& a) {
    return a.type==cgltf_type_vec4&&!a.normalized&&
      (a.component_type==cgltf_component_type_r_8u||
       a.component_type==cgltf_component_type_r_16u);
}
bool valid_weights(const cgltf_accessor& a) {
    return a.type==cgltf_type_vec4&&
      ((a.component_type==cgltf_component_type_r_32f&&!a.normalized)||
       (a.normalized&&(a.component_type==cgltf_component_type_r_8u||
                       a.component_type==cgltf_component_type_r_16u)));
}
bool valid_alignment(const cgltf_data& data,std::string& error) {
    for(cgltf_size i=0;i<data.accessors_count;++i) {
        const auto& a=data.accessors[i];
        const cgltf_size component=cgltf_component_size(a.component_type);
        if(!a.count||!component){error="Accessor has zero count or invalid component type";return false;}
        if(a.buffer_view) {
            cgltf_size offset=0;
            if(!add_checked(a.buffer_view->offset,a.offset,offset)||offset%component) {
                error="Accessor byteOffset is misaligned";return false;
            }
        }
        if(a.is_sparse) {
            const auto& sp=a.sparse;
            const cgltf_size index_size=cgltf_component_size(sp.indices_component_type);
            cgltf_size index_offset=0;
            if(!index_size||!sp.indices_buffer_view||!sp.values_buffer_view||
               !add_checked(sp.indices_buffer_view->offset,sp.indices_byte_offset,index_offset)||
               index_offset%index_size) {
                error="Sparse accessor indices are missing or misaligned";return false;
            }
        }
    }
    return true;
}
bool validate_uris(const cgltf_data& data,Report& report) {
    std::uint64_t total=0;
    for(cgltf_size i=0;i<data.buffers_count;++i) {
        const auto& buffer=data.buffers[i];
        if(!buffer.size||buffer.size>kMaxBuffers) {
            issue(report,Severity::Error,"BUFFER_SIZE_INVALID","Buffer byteLength is invalid or too large");
            return false;
        }
        if(buffer.size>kMaxBuffers-total) {
            issue(report,Severity::Error,"BUFFER_BUDGET_EXCEEDED","Combined buffer payload exceeds 256 MiB");
            return false;
        }
        total+=buffer.size;
        if(!buffer.uri)continue;
        const std::string uri(buffer.uri);
        if(uri.rfind("data:",0)==0)continue;
        if(uri.empty()||uri.find("://")!=std::string::npos||uri.find(':')!=std::string::npos||
           uri.find('?')!=std::string::npos||uri.find('#')!=std::string::npos||
           uri.find('\\')!=std::string::npos) {
            issue(report,Severity::Error,"BUFFER_URI_UNSUPPORTED",
                  "Only relative local paths and base64 data URIs are supported");
            return false;
        }
    }
    report.buffer_bytes=static_cast<std::size_t>(total);
    return true;
}
void bounds(Report& r,const float* p) {
    if(!r.has_bounds) {
        for(std::size_t n=0;n<3;++n)r.bounds_min[n]=r.bounds_max[n]=p[n];
        r.has_bounds=true;return;
    }
    for(std::size_t n=0;n<3;++n) {
        r.bounds_min[n]=std::min(r.bounds_min[n],p[n]);
        r.bounds_max[n]=std::max(r.bounds_max[n],p[n]);
    }
}

bool inspect_primitive(const cgltf_primitive& p,const cgltf_mesh& mesh,const cgltf_data& data,
                       std::size_t mi,std::size_t pi,DecodeBudget& budget,Report& r) {
    std::string error;
    const auto* pos=attr(p,cgltf_attribute_type_position);
    if(!pos||pos->type!=cgltf_type_vec3||pos->component_type!=cgltf_component_type_r_32f) {
        issue(r,Severity::Error,"POSITION_FORMAT_INVALID",
              "Mesh "+std::to_string(mi)+", primitive "+std::to_string(pi)+" needs FLOAT VEC3 POSITION");
        return false;
    }
    std::vector<float> positions;
    if(!unpack(pos,3,budget,positions,error)||!finite_values(positions)) {
        issue(r,Severity::Error,"POSITION_DECODE_FAILED",error.empty()?"POSITION has non-finite values":error);
        return false;
    }
    const std::size_t vertices=static_cast<std::size_t>(pos->count);
    if(vertices>kMaxVertices-r.vertex_count) {
        issue(r,Severity::Error,"VERTEX_LIMIT_EXCEEDED","Model exceeds eight million vertices");return false;
    }
    for(std::size_t v=0;v<vertices;++v)bounds(r,positions.data()+v*3);
    add_count(r,r.vertex_count,vertices,"VERTEX_COUNT_OVERFLOW");
    add_count(r,r.primitive_count,1,"PRIMITIVE_COUNT_OVERFLOW");

    const auto* normal=attr(p,cgltf_attribute_type_normal);
    if(normal) {
        std::vector<float> values;
        if(!valid_normal(*normal)||normal->count!=pos->count||
           !unpack(normal,3,budget,values,error)||!finite_values(values)) {
            issue(r,Severity::Error,"NORMAL_INVALID",error.empty()?"NORMAL accessor format or values are invalid":error);
            return false;
        }
        add_count(r,r.normal_vertex_count,vertices,"NORMAL_COUNT_OVERFLOW");
    }
    const auto* uv=attr(p,cgltf_attribute_type_texcoord,0);
    if(uv) {
        std::vector<float> values;
        if(!valid_uv(*uv)||uv->count!=pos->count||
           !unpack(uv,2,budget,values,error)||!finite_values(values)) {
            issue(r,Severity::Error,"TEXCOORD_INVALID",error.empty()?"TEXCOORD_0 accessor format or values are invalid":error);
            return false;
        }
        add_count(r,r.texcoord_vertex_count,vertices,"TEXCOORD_COUNT_OVERFLOW");
    }

    const auto* j0=attr(p,cgltf_attribute_type_joints,0);
    const auto* j1=attr(p,cgltf_attribute_type_joints,1);
    const auto* w0=attr(p,cgltf_attribute_type_weights,0);
    const auto* w1=attr(p,cgltf_attribute_type_weights,1);
    const bool has_skin_attributes=j0||j1||w0||w1;
    bool is_skinned=false;
    std::size_t skin_joint_limit=std::numeric_limits<std::size_t>::max();
    for(cgltf_size ni=0;ni<data.nodes_count;++ni) {
        const auto& node=data.nodes[ni];
        if(node.mesh==&mesh&&node.skin) {
            is_skinned=true;
            skin_joint_limit=std::min(skin_joint_limit,static_cast<std::size_t>(node.skin->joints_count));
        }
    }
    if(has_skin_attributes&&!is_skinned) {
        issue(r,Severity::Error,"JOINTS_WITHOUT_SKIN","Mesh has JOINTS/WEIGHTS but is not bound to a skin");return false;
    }
    if(is_skinned&&(!j0||!w0)) {
        issue(r,Severity::Error,"SKIN_ATTRIBUTES_MISSING","Skinned mesh needs JOINTS_0 and WEIGHTS_0");return false;
    }
    if((j0==nullptr)!=(w0==nullptr)||(j1==nullptr)!=(w1==nullptr)||((j1||w1)&&(!j0||!w0))) {
        issue(r,Severity::Error,"SKIN_ATTRIBUTE_PAIR_INVALID","JOINTS_n and WEIGHTS_n attributes must be paired");return false;
    }
    if(j0) {
        const cgltf_accessor* ja[]={j0,j1};
        const cgltf_accessor* wa[]={w0,w1};
        const std::size_t sets=j1?2:1;
        std::vector<float> joints[2],weights[2];
        for(std::size_t set=0;set<sets;++set) {
            if(!valid_joints(*ja[set])||!valid_weights(*wa[set])||
               ja[set]->count!=pos->count||wa[set]->count!=pos->count||
               !unpack(ja[set],4,budget,joints[set],error)||
               !unpack(wa[set],4,budget,weights[set],error)||
               !finite_values(joints[set])||!finite_values(weights[set])) {
                issue(r,Severity::Error,"SKIN_ATTRIBUTE_INVALID",
                      error.empty()?"JOINTS/WEIGHTS format or payload is invalid":error);
                return false;
            }
        }
        bool weight_warning=false;
        for(std::size_t v=0;v<vertices;++v) {
            float sum=0.0F;
            for(std::size_t set=0;set<sets;++set)for(std::size_t c=0;c<4;++c) {
                const std::size_t offset=v*4+c;
                const float joint=joints[set][offset],weight=weights[set][offset];
                if(joint<0.0F||std::floor(joint)!=joint||joint>=static_cast<float>(skin_joint_limit)) {
                    issue(r,Severity::Error,"JOINT_INDEX_OUT_OF_RANGE","JOINTS references a joint outside its bound skin");
                    return false;
                }
                if(weight<0.0F) {
                    issue(r,Severity::Error,"WEIGHT_NEGATIVE","Skin weights must be non-negative");return false;
                }
                sum+=weight;
            }
            if(!std::isfinite(sum)||sum<=0.0F) {
                issue(r,Severity::Error,"WEIGHT_SUM_INVALID","Each skinned vertex needs positive finite total weights");return false;
            }
            if(std::fabs(sum-1.0F)>0.05F)weight_warning=true;
            add_count(r,r.skinned_vertex_count,1,"SKINNED_VERTEX_COUNT_OVERFLOW");
        }
        if(weight_warning)issue(r,Severity::Warning,"WEIGHTS_NOT_NORMALIZED",
                                "Some influence weights do not sum to approximately 1.0");
    }

    if(p.indices) {
        const auto& idx=*p.indices;
        if(idx.type!=cgltf_type_scalar||!idx.count||
           (idx.component_type!=cgltf_component_type_r_8u&&
            idx.component_type!=cgltf_component_type_r_16u&&
            idx.component_type!=cgltf_component_type_r_32u)) {
            issue(r,Severity::Error,"INDEX_FORMAT_INVALID","Indices must be a non-empty unsigned SCALAR accessor");return false;
        }
        std::vector<float> indices;
        if(!unpack(&idx,1,budget,indices,error)||!finite_values(indices)) {
            issue(r,Severity::Error,"INDEX_DECODE_FAILED",error.empty()?"Index payload is non-finite":error);return false;
        }
        for(float index:indices)if(index<0.0F||std::floor(index)!=index||index>=static_cast<float>(vertices)) {
            issue(r,Severity::Error,"INDEX_OUT_OF_RANGE","Primitive index references a vertex outside POSITION");return false;
        }
        add_count(r,r.index_count,indices.size(),"INDEX_COUNT_OVERFLOW");
    } else add_count(r,r.index_count,vertices,"INDEX_COUNT_OVERFLOW");

    const cgltf_size count=p.indices?p.indices->count:pos->count;
    cgltf_size triangles=0;
    if(p.type==cgltf_primitive_type_triangles) {
        if(count%3) {
            issue(r,Severity::Error,"TRIANGLE_INDEX_COUNT_INVALID","Triangle-list count must be divisible by three");return false;
        }
        triangles=count/3;
    } else if(p.type==cgltf_primitive_type_triangle_strip||p.type==cgltf_primitive_type_triangle_fan) {
        triangles=count>=3?count-2:0;
    }
    add_count(r,r.triangle_count,static_cast<std::size_t>(triangles),"TRIANGLE_COUNT_OVERFLOW");
    return true;
}
} // namespace

bool Report::valid() const noexcept { return error_count()==0; }
std::size_t Report::error_count() const noexcept {
    return static_cast<std::size_t>(std::count_if(issues.begin(),issues.end(),
        [](const Issue& i){return i.severity==Severity::Error;}));
}

Report inspect(const fs::path& input) {
    Report report;
    FileContext context;
    try {
        std::error_code ec;
        const auto status=fs::symlink_status(input,ec);
        if(ec||status.type()==fs::file_type::not_found) {
            issue(report,Severity::Error,"FILE_NOT_FOUND","Model file does not exist");return report;
        }
        if(fs::is_symlink(status)||!fs::is_regular_file(status)) {
            issue(report,Severity::Error,"INVALID_MODEL_FILE","Model must be a regular non-symlink file");return report;
        }
        std::string ext=input.extension().string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(ext!=".gltf"&&ext!=".glb") {
            issue(report,Severity::Error,"UNSUPPORTED_EXTENSION","Only .gltf and .glb are supported");return report;
        }
        context.source=fs::canonical(input,ec);
        if(ec) {issue(report,Severity::Error,"MODEL_PATH_INVALID","Model path could not be canonicalized");return report;}
        context.root=context.source.parent_path();
        const auto source_size=fs::file_size(context.source,ec);
        if(ec||!source_size) {issue(report,Severity::Error,"EMPTY_OR_UNREADABLE_FILE","Model is empty or unreadable");return report;}
        if(source_size>kMaxFile) {issue(report,Severity::Error,"FILE_TOO_LARGE","Model exceeds the 256 MiB limit");return report;}

        cgltf_options options{};
        options.file.read=safe_file_read;
        options.file.release=safe_file_release;
        options.file.user_data=&context;
        options.json_token_count=kMaxTokens;
        cgltf_data* raw=nullptr;
        const auto parsed=cgltf_parse_file(&options,context.source.string().c_str(),&raw);
        std::unique_ptr<cgltf_data,DataDeleter> data(raw);
        if(parsed!=cgltf_result_success||!data) {
            issue(report,Severity::Error,"PARSE_FAILED",context.error.empty()?result_text(parsed):context.error);
            return report;
        }
        report.format=data->file_type==cgltf_file_type_glb?"glb":"gltf";
        if(!data->asset.version||std::string(data->asset.version)!="2.0") {
            issue(report,Severity::Error,"GLTF_VERSION_UNSUPPORTED","Model must declare glTF asset version 2.0");return report;
        }
        if(!validate_uris(*data,report))return report;
        std::string align_error;
        if(!valid_alignment(*data,align_error)) {
            issue(report,Severity::Error,"ACCESSOR_ALIGNMENT_INVALID",align_error);return report;
        }
        auto valid=cgltf_validate(data.get());
        if(valid!=cgltf_result_success) {
            issue(report,Severity::Error,"GLTF_STRUCTURE_INVALID",result_text(valid));return report;
        }
        const auto loaded=cgltf_load_buffers(&options,data.get(),context.source.string().c_str());
        if(loaded!=cgltf_result_success) {
            issue(report,Severity::Error,"BUFFER_LOAD_FAILED",context.error.empty()?result_text(loaded):context.error);
            return report;
        }
        for(cgltf_size i=0;i<data->buffers_count;++i)if(!data->buffers[i].data) {
            issue(report,Severity::Error,"BUFFER_DATA_MISSING","A declared model buffer has no readable payload");return report;
        }
        valid=cgltf_validate(data.get());
        if(valid!=cgltf_result_success) {
            issue(report,Severity::Error,"GLTF_PAYLOAD_INVALID",result_text(valid));return report;
        }

        report.mesh_count=data->meshes_count;
        report.node_count=data->nodes_count;
        report.scene_count=data->scenes_count;
        report.skin_count=data->skins_count;
        report.material_count=data->materials_count;
        report.animation_count=data->animations_count;

        for(cgltf_size i=0;i<data->skins_count;++i) {
            if(!data->skins[i].joints_count)
                issue(report,Severity::Error,"SKIN_WITHOUT_JOINTS","A skin declares no joints");
            else add_count(report,report.joint_count,data->skins[i].joints_count,"JOINT_COUNT_OVERFLOW");
        }
        for(cgltf_size i=0;i<data->nodes_count;++i) {
            const auto& n=data->nodes[i];
            if(n.skin&&!n.mesh)issue(report,Severity::Error,"SKIN_WITHOUT_MESH","A node binds a skin without a mesh");
            if(n.skin&&n.mesh)add_count(report,report.skinned_mesh_count,1,"SKINNED_MESH_COUNT_OVERFLOW");
        }

        DecodeBudget budget;
        for(cgltf_size mi=0;mi<data->meshes_count;++mi) {
            const auto& mesh=data->meshes[mi];
            if(!mesh.primitives_count) {
                issue(report,Severity::Error,"MESH_WITHOUT_PRIMITIVES","A mesh has no primitives");continue;
            }
            for(cgltf_size pi=0;pi<mesh.primitives_count;++pi)
                inspect_primitive(mesh.primitives[pi],mesh,*data,mi,pi,budget,report);
        }
        if(!report.mesh_count)issue(report,Severity::Error,"NO_MESHES","No mesh was found");
        if(!report.skin_count)issue(report,Severity::Warning,"NO_SKIN","No skin/skeleton was found");
        if(!report.skinned_mesh_count&&report.skin_count)
            issue(report,Severity::Warning,"NO_SKINNED_MESH","No mesh node is bound to a skin");
        if(!report.scene_count)issue(report,Severity::Warning,"NO_SCENES","No scene is declared");
    } catch(const fs::filesystem_error& e) {
        issue(report,Severity::Error,"FILESYSTEM_ERROR",e.what());
    } catch(const std::exception& e) {
        issue(report,Severity::Error,"INSPECTION_ERROR",e.what());
    } catch(...) {
        issue(report,Severity::Error,"UNKNOWN_ERROR","Unknown model inspection error");
    }
    return report;
}
}
