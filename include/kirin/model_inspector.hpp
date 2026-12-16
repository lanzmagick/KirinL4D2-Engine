#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>
namespace kirin::model {
enum class Severity { Warning, Error };
struct Issue { Severity severity; std::string code; std::string message; };
struct Report {
    std::string format = "unknown";
    std::size_t mesh_count = 0, primitive_count = 0, vertex_count = 0, triangle_count = 0;
    std::size_t node_count = 0, scene_count = 0, skin_count = 0, joint_count = 0;
    std::size_t skinned_mesh_count = 0, material_count = 0, animation_count = 0;
    std::vector<Issue> issues;
    bool valid() const noexcept;
    std::size_t error_count() const noexcept;
};
// Metadata inspection only. Binary buffers are not loaded or decoded.
Report inspect(const std::filesystem::path& model_file);
} // namespace kirin::model
