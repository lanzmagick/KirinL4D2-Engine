#pragma once
#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>
namespace kirin::model {
enum class Severity { Warning, Error };
struct Issue { Severity severity; std::string code; std::string message; };
struct Report {
    std::string format="unknown";
    std::size_t mesh_count=0,primitive_count=0,vertex_count=0,index_count=0,triangle_count=0;
    std::size_t node_count=0,scene_count=0,skin_count=0,joint_count=0,skinned_mesh_count=0;
    std::size_t skinned_vertex_count=0,normal_vertex_count=0,texcoord_vertex_count=0;
    std::size_t material_count=0,animation_count=0,buffer_bytes=0;
    bool has_bounds=false;
    std::array<float,3> bounds_min{{0.0F,0.0F,0.0F}};
    std::array<float,3> bounds_max{{0.0F,0.0F,0.0F}};
    std::vector<Issue> issues;
    bool valid() const noexcept;
    std::size_t error_count() const noexcept;
};
enum class ExportStatus { Success, InvalidModel, UnsupportedModel, IoError };
Report inspect(const std::filesystem::path& model_file);
ExportStatus export_source_files(const std::filesystem::path& model_file,
    const std::filesystem::path& output_directory,const std::string& model_name,
    std::string& error);
}
