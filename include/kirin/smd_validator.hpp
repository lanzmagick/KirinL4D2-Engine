#pragma once
#include <cstddef>
#include <filesystem>
#include <string>

namespace kirin::source {
struct SmdValidationReport {
    bool valid = false;
    std::size_t bone_count = 0;
    std::size_t triangle_count = 0;
    std::string message;
};
SmdValidationReport validate_smd_file(const std::filesystem::path& path);
}
