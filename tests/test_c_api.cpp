#include "kirin/c_api.h"

#ifndef KIRIN_FAKE_STUDIOMDL
#error KIRIN_FAKE_STUDIOMDL is required for the shared C API test
#endif

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static bool put_file(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << content;
    return static_cast<bool>(output);
}

int main() {
    const fs::path root = fs::temp_directory_path() / "kirin_c_api_test";
    fs::remove_all(root);
    fs::create_directories(root);

    if (kirin_api_version() != KIRIN_ENGINE_API_VERSION) return 1;
    const char* version = kirin_engine_version();
    if (version == nullptr || std::string(version).empty()) return 2;

    char error[512] = {};
    size_t required = 0;
    auto status = kirin_validate_addon_json(root.string().c_str(), nullptr, 0,
                                           &required, error, sizeof(error));
    if (status != KIRIN_STATUS_BUFFER_TOO_SMALL || required == 0) return 3;
    std::vector<char> report(required, '\0');
    status = kirin_validate_addon_json(root.string().c_str(), report.data(), report.size(),
                                       &required, error, sizeof(error));
    if (status != KIRIN_STATUS_VALIDATION_FAILED) return 4;
    if (std::string(report.data()).find("MISSING_ADDONINFO") == std::string::npos) return 5;

    if (!put_file(root / "addoninfo.txt", "AddonInfo { }")) return 6;
    if (!put_file(root / "models/survivors/survivor_mechanic.mdl", "mdl")) return 7;
    if (!put_file(root / "models/survivors/survivor_mechanic.vvd", "vvd")) return 8;
    if (!put_file(root / "models/survivors/survivor_mechanic.dx90.vtx", "vtx")) return 9;

    required = 0;
    status = kirin_validate_addon_json(root.string().c_str(), nullptr, 0,
                                       &required, error, sizeof(error));
    if (status != KIRIN_STATUS_BUFFER_TOO_SMALL || required == 0) return 10;
    report.assign(required, '\0');
    status = kirin_validate_addon_json(root.string().c_str(), report.data(), report.size(),
                                       &required, error, sizeof(error));
    if (status != KIRIN_STATUS_OK) return 11;
    if (std::string(report.data()).find("\"valid\":true") == std::string::npos) return 12;

    const fs::path archive = fs::temp_directory_path() / "kirin_c_api_test.zip";
    status = kirin_build_addon_zip(root.string().c_str(), archive.string().c_str(),
                                   error, sizeof(error));
    if (status != KIRIN_STATUS_OK || !fs::exists(archive)) return 13;
    std::ifstream input(archive, std::ios::binary);
    char signature[4] = {};
    input.read(signature, sizeof(signature));
    if (!input || signature[0] != 'P' || signature[1] != 'K' ||
        static_cast<unsigned char>(signature[2]) != 3 ||
        static_cast<unsigned char>(signature[3]) != 4) return 14;

    const fs::path invalid_archive = root / "inside.zip";
    status = kirin_build_addon_zip(root.string().c_str(), invalid_archive.string().c_str(),
                                   error, sizeof(error));
    if (status != KIRIN_STATUS_INVALID_ARGUMENT || fs::exists(invalid_archive)) return 15;

    const fs::path game = root / "compiler_game";
    if (!fs::create_directories(game)) return 16;
    if (!put_file(root / "compile.qc", "$modelname \"models/c_api_model.mdl\"\n")) return 17;
    char compile_error[512] = {};
    int compiler_exit = -1;
    const fs::path compiler_log = root / "compiler.log";
    const auto compile_status = kirin_compile_source_model(
        KIRIN_FAKE_STUDIOMDL, game.string().c_str(),
        (root / "compile.qc").string().c_str(), compiler_log.string().c_str(),
        5000, &compiler_exit, compile_error, sizeof(compile_error));
    if (compile_status != KIRIN_STATUS_OK || compiler_exit != 0) return 18;
    if (!fs::exists(game / "models/c_api_model.mdl") ||
        !fs::exists(game / "models/c_api_model.vvd") ||
        !fs::exists(game / "models/c_api_model.dx90.vtx") ||
        !fs::exists(compiler_log)) return 19;

    fs::remove_all(root);
    fs::remove(archive);
    return 0;
}
