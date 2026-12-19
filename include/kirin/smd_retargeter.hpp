#pragma once
#include <filesystem>
#include <string>
namespace kirin::source {
enum class RetargetStatus { Success, InvalidInput, InvalidMapping, Unsupported, IoError };
RetargetStatus retarget_smd_file(const std::filesystem::path& source_smd,
    const std::filesystem::path& target_rig_smd,
    const std::filesystem::path& mapping_file,
    const std::filesystem::path& output_directory,
    const std::string& model_name, std::string& error);
}
