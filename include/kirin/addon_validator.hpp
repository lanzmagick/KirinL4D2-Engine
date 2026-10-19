#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace kirin::addon {
enum class Severity { Warning, Error };
struct Issue {
    Severity severity;
    std::string code;
    std::string message;
};
struct Report {
    std::vector<Issue> issues;
    std::size_t model_count = 0;
    std::size_t material_count = 0;
    bool valid() const noexcept;
    std::size_t error_count() const noexcept;
};
// Structural validation only; binary MDL/VVD/VTX validity is NOT checked.
Report inspect(const std::filesystem::path& addon_directory);
}
