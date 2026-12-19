#pragma once
#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace kirin::source {
struct SmdBone {
    std::size_t id = 0;
    int parent = -1;
    std::string name;
    std::array<double, 3> translation{{0.0, 0.0, 0.0}};
    std::array<double, 3> rotation{{0.0, 0.0, 0.0}};
};

struct SmdValidationReport {
    bool valid = false;
    std::size_t bone_count = 0;
    std::size_t triangle_count = 0;
    std::vector<SmdBone> bones;
    std::string message;
};

// When require_triangles is false, a skeleton-only reference rig is accepted.
SmdValidationReport validate_smd_file(
    const std::filesystem::path& path,
    bool require_triangles = true);
}
