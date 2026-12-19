#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace kirin::source {
enum class CompileStatus { Success, InvalidInput, IoError, LaunchError, CompilerFailed, TimedOut, MissingOutput };
struct CompileReport {
    CompileStatus status = CompileStatus::InvalidInput;
    bool success = false;
    bool timed_out = false;
    int exit_code = -1;
    std::filesystem::path model_file;
    std::filesystem::path log_file;
    std::vector<std::filesystem::path> outputs;
    std::string message;
};
CompileReport compile_with_studiomdl(
    const std::filesystem::path& compiler_executable,
    const std::filesystem::path& game_directory,
    const std::filesystem::path& qc_file,
    const std::filesystem::path& log_file,
    std::uint32_t timeout_ms = 900000);
}
