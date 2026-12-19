#include "kirin/c_api.h"
#include "kirin/addon_validator.hpp"
#include "kirin/engine.hpp"
#include "kirin/model_inspector.hpp"
#include "kirin/smd_validator.hpp"
#include "kirin/smd_retargeter.hpp"
#include "kirin/source_compiler.hpp"
#include "kirin/zip.hpp"
#include <algorithm>
#include <exception>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>
static_assert(kirin::kEngineApiVersion==KIRIN_ENGINE_API_VERSION,"C ABI version mismatch");
namespace {
namespace fs=std::filesystem;
void write_message(char* d,size_t cap,const std::string& s) noexcept {
    if(!d||!cap)return;
    const size_t n=s.size()<cap-1?s.size():cap-1;
    for(size_t i=0;i<n;++i)d[i]=s[i];
    d[n]='\0';
}
std::string escape_json(const std::string& s) {
    std::ostringstream o;
    for(unsigned char c:s)switch(c) {
    case '"':o<<"\\\"";break;case '\\':o<<"\\\\";break;case '\b':o<<"\\b";break;
    case '\f':o<<"\\f";break;case '\n':o<<"\\n";break;case '\r':o<<"\\r";break;case '\t':o<<"\\t";break;
    default:if(c<0x20){static const char h[]="0123456789abcdef";o<<"\\u00"<<h[c>>4]<<h[c&15];}
            else o<<static_cast<char>(c);
    }
    return o.str();
}
std::string addon_json(const kirin::addon::Report& r) {
    std::ostringstream o;
    o<<"{\"valid\":"<<(r.valid()?"true":"false")<<",\"model_count\":"<<r.model_count
     <<",\"material_count\":"<<r.material_count<<",\"error_count\":"<<r.error_count()<<",\"issues\":[";
    for(size_t i=0;i<r.issues.size();++i){const auto& x=r.issues[i];if(i)o<<',';
        o<<"{\"severity\":\""<<(x.severity==kirin::addon::Severity::Error?"error":"warning")
         <<"\",\"code\":\""<<escape_json(x.code)<<"\",\"message\":\""<<escape_json(x.message)<<"\"}";}
    o<<"]}";return o.str();
}
std::string model_json(const kirin::model::Report& r) {
    std::ostringstream o;
    o<<"{\"valid\":"<<(r.valid()?"true":"false")<<",\"format\":\""<<escape_json(r.format)
     <<"\",\"mesh_count\":"<<r.mesh_count<<",\"primitive_count\":"<<r.primitive_count
     <<",\"vertex_count\":"<<r.vertex_count<<",\"index_count\":"<<r.index_count
     <<",\"triangle_count\":"<<r.triangle_count<<",\"node_count\":"<<r.node_count
     <<",\"scene_count\":"<<r.scene_count<<",\"skin_count\":"<<r.skin_count
     <<",\"joint_count\":"<<r.joint_count<<",\"skinned_mesh_count\":"<<r.skinned_mesh_count
     <<",\"skinned_vertex_count\":"<<r.skinned_vertex_count
     <<",\"normal_vertex_count\":"<<r.normal_vertex_count
     <<",\"texcoord_vertex_count\":"<<r.texcoord_vertex_count
     <<",\"material_count\":"<<r.material_count<<",\"animation_count\":"<<r.animation_count
     <<",\"buffer_bytes\":"<<r.buffer_bytes<<",\"has_bounds\":"<<(r.has_bounds?"true":"false")
     <<",\"bounds_min\":["<<r.bounds_min[0]<<','<<r.bounds_min[1]<<','<<r.bounds_min[2]<<']'
     <<",\"bounds_max\":["<<r.bounds_max[0]<<','<<r.bounds_max[1]<<','<<r.bounds_max[2]<<']'
     <<",\"error_count\":"<<r.error_count()<<",\"issues\":[";
    for(size_t i=0;i<r.issues.size();++i){const auto& x=r.issues[i];if(i)o<<',';
        o<<"{\"severity\":\""<<(x.severity==kirin::model::Severity::Error?"error":"warning")
         <<"\",\"code\":\""<<escape_json(x.code)<<"\",\"message\":\""<<escape_json(x.message)<<"\"}";}
    o<<"]}";return o.str();
}
bool path_inside(const fs::path& child,const fs::path& parent) {
    const auto rel=child.lexically_relative(parent);
    return !rel.empty()&&!rel.is_absolute()&&*rel.begin()!="..";
}
kirin_status package_error(kirin_status s,char* e,size_t cap,const std::string& m) noexcept {
    write_message(e,cap,m);return s;
}
}
extern "C" {
int kirin_api_version(void){return KIRIN_ENGINE_API_VERSION;}
const char* kirin_engine_version(void){return kirin::engine_version();}

kirin_status kirin_validate_addon_json(const char* dir,char* out,size_t cap,size_t* required,
                                       char* err,size_t errcap) {
    if(required)*required=0;if(err&&errcap)err[0]='\0';
    if(!dir||!dir[0]||!required||(!out&&cap)) {
        write_message(err,errcap,"Invalid addon directory or output buffer");return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        const auto r=kirin::addon::inspect(fs::path(dir));const auto json=addon_json(r);
        *required=json.size()+1;
        if(!out||cap<*required)return KIRIN_STATUS_BUFFER_TOO_SMALL;
        write_message(out,cap,json);return r.valid()?KIRIN_STATUS_OK:KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& e) {write_message(err,errcap,e.what());return KIRIN_STATUS_INTERNAL_ERROR;}
      catch(...) {write_message(err,errcap,"Unknown native engine error");return KIRIN_STATUS_INTERNAL_ERROR;}
}

kirin_status kirin_inspect_model_json(const char* path,char* out,size_t cap,size_t* required,
                                      char* err,size_t errcap) {
    if(required)*required=0;if(err&&errcap)err[0]='\0';
    if(!path||!path[0]||!required||(!out&&cap)) {
        write_message(err,errcap,"Invalid model file or output buffer");return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        const auto r=kirin::model::inspect(fs::path(path));const auto json=model_json(r);
        *required=json.size()+1;
        if(!out||cap<*required)return KIRIN_STATUS_BUFFER_TOO_SMALL;
        write_message(out,cap,json);return r.valid()?KIRIN_STATUS_OK:KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& e) {write_message(err,errcap,e.what());return KIRIN_STATUS_INTERNAL_ERROR;}
      catch(...) {write_message(err,errcap,"Unknown model inspection error");return KIRIN_STATUS_INTERNAL_ERROR;}
}

kirin_status kirin_build_addon_zip(const char* dir,const char* zip,char* err,size_t errcap) {
    if(err&&errcap)err[0]='\0';
    if(!dir||!dir[0]||!zip||!zip[0])
        return package_error(KIRIN_STATUS_INVALID_ARGUMENT,err,errcap,"Addon directory and output ZIP path are required");
    try {
        const fs::path input(dir);
        if(fs::is_symlink(fs::symlink_status(input)))
            return package_error(KIRIN_STATUS_VALIDATION_FAILED,err,errcap,"Addon root must not be a symlink");
        const fs::path root=fs::canonical(input);
        if(!fs::is_directory(root))return package_error(KIRIN_STATUS_IO_ERROR,err,errcap,"Addon path is not a directory");
        const fs::path destination=fs::weakly_canonical(fs::absolute(fs::path(zip)));
        if(path_inside(destination,root))
            return package_error(KIRIN_STATUS_INVALID_ARGUMENT,err,errcap,"Output ZIP must be outside addon directory");
        const auto report=kirin::addon::inspect(root);
        if(!report.valid())
            return package_error(KIRIN_STATUS_VALIDATION_FAILED,err,errcap,"Addon validation failed; inspect JSON report for details");
        std::vector<kirin::zip::Entry> entries;
        for(const auto& entry:fs::recursive_directory_iterator(root)) {
            const auto st=entry.symlink_status();
            if(fs::is_symlink(st))
                return package_error(KIRIN_STATUS_VALIDATION_FAILED,err,errcap,"Symlinks are not supported in addon packages");
            if(fs::is_directory(st))continue;
            if(!fs::is_regular_file(st))
                return package_error(KIRIN_STATUS_VALIDATION_FAILED,err,errcap,"Addon contains an unsupported filesystem entry");
            entries.push_back({entry.path(),entry.path().lexically_relative(root).generic_string()});
        }
        std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return a.archive_path<b.archive_path;});
        std::string zip_error;
        if(!kirin::zip::write_archive(entries,destination,zip_error))
            return package_error(KIRIN_STATUS_IO_ERROR,err,errcap,zip_error);
        return KIRIN_STATUS_OK;
    } catch(const fs::filesystem_error& e) {return package_error(KIRIN_STATUS_IO_ERROR,err,errcap,e.what());}
      catch(const std::exception& e) {return package_error(KIRIN_STATUS_INTERNAL_ERROR,err,errcap,e.what());}
      catch(...) {return package_error(KIRIN_STATUS_INTERNAL_ERROR,err,errcap,"Unknown native engine error");}
}

kirin_status kirin_export_model_source(
    const char* model_file,const char* output_directory,const char* model_name,
    char* error,size_t error_capacity) {
    if(error&&error_capacity)error[0]='\0';
    if(!model_file||!model_file[0]||!output_directory||!output_directory[0]||
       !model_name||!model_name[0]) {
        write_message(error,error_capacity,"Model file, output directory and model name are required");
        return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        std::string message;
        const auto status=kirin::model::export_source_files(
            fs::path(model_file),fs::path(output_directory),model_name,message);
        if(status==kirin::model::ExportStatus::Success)return KIRIN_STATUS_OK;
        write_message(error,error_capacity,message);
        return status==kirin::model::ExportStatus::IoError
            ? KIRIN_STATUS_IO_ERROR : KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& exception) {
        write_message(error,error_capacity,exception.what());
        return KIRIN_STATUS_INTERNAL_ERROR;
    } catch(...) {
        write_message(error,error_capacity,"Unknown SMD/QC export error");
        return KIRIN_STATUS_INTERNAL_ERROR;
    }
}


kirin_status kirin_validate_smd(const char* smd_file,char* error,size_t error_capacity) {
    if(error&&error_capacity)error[0]='\0';
    if(!smd_file||!smd_file[0]) {
        write_message(error,error_capacity,"SMD file path is required");
        return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        const auto report=kirin::source::validate_smd_file(fs::path(smd_file));
        if(report.valid)return KIRIN_STATUS_OK;
        write_message(error,error_capacity,report.message);
        return KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& exception) {
        write_message(error,error_capacity,exception.what());
        return KIRIN_STATUS_INTERNAL_ERROR;
    } catch(...) {
        write_message(error,error_capacity,"Unknown SMD validation error");
        return KIRIN_STATUS_INTERNAL_ERROR;
    }
}


kirin_status kirin_retarget_source_smd(
    const char* source_smd,const char* target_rig_smd,const char* mapping_file,
    const char* output_directory,const char* model_name,char* error,size_t error_capacity) {
    if(error&&error_capacity)error[0]='\0';
    if(!source_smd||!source_smd[0]||!target_rig_smd||!target_rig_smd[0]||
       !mapping_file||!mapping_file[0]||!output_directory||!output_directory[0]||
       !model_name||!model_name[0]) {
        write_message(error,error_capacity,"Source SMD, target rig, mapping, output directory and model name are required");
        return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        std::string message;
        const auto status=kirin::source::retarget_smd_file(
            fs::path(source_smd),fs::path(target_rig_smd),fs::path(mapping_file),
            fs::path(output_directory),model_name,message);
        if(status==kirin::source::RetargetStatus::Success)return KIRIN_STATUS_OK;
        write_message(error,error_capacity,message);
        if(status==kirin::source::RetargetStatus::IoError)return KIRIN_STATUS_IO_ERROR;
        return KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& exception) {
        write_message(error,error_capacity,exception.what());
        return KIRIN_STATUS_INTERNAL_ERROR;
    } catch(...) {
        write_message(error,error_capacity,"Unknown SMD retargeting error");
        return KIRIN_STATUS_INTERNAL_ERROR;
    }
}


kirin_status kirin_compile_source_model(
    const char* compiler,const char* game_directory,const char* qc_file,const char* log_file,
    unsigned int timeout_ms,int* exit_code,char* error,size_t error_capacity) {
    if(exit_code)*exit_code=-1;
    if(error&&error_capacity)error[0]='\0';
    if(!compiler||!compiler[0]||!game_directory||!game_directory[0]||
       !qc_file||!qc_file[0]||!log_file||!log_file[0]||!exit_code) {
        write_message(error,error_capacity,"Compiler, game directory, QC, log and exit-code output are required");
        return KIRIN_STATUS_INVALID_ARGUMENT;
    }
    try {
        const auto report=kirin::source::compile_with_studiomdl(
            fs::path(compiler),fs::path(game_directory),fs::path(qc_file),
            fs::path(log_file),timeout_ms);
        *exit_code=report.exit_code;
        if(report.success)return KIRIN_STATUS_OK;
        write_message(error,error_capacity,report.message+
            (report.log_file.empty()?std::string():"; log: "+report.log_file.string()));
        if(report.status==kirin::source::CompileStatus::IoError||
           report.status==kirin::source::CompileStatus::LaunchError)return KIRIN_STATUS_IO_ERROR;
        if(report.status==kirin::source::CompileStatus::InvalidInput)return KIRIN_STATUS_INVALID_ARGUMENT;
        return KIRIN_STATUS_VALIDATION_FAILED;
    } catch(const std::exception& exception) {
        write_message(error,error_capacity,exception.what());
        return KIRIN_STATUS_INTERNAL_ERROR;
    } catch(...) {
        write_message(error,error_capacity,"Unknown Source compiler invocation error");
        return KIRIN_STATUS_INTERNAL_ERROR;
    }
}

}
