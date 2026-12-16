#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include "kirin/model_inspector.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <system_error>

namespace kirin::model {
namespace {
namespace fs = std::filesystem;
constexpr std::uint64_t kMaximumModelFileBytes = 256ULL * 1024ULL * 1024ULL;
constexpr cgltf_size kMaximumJsonTokens = 1'000'000;

void add_issue(Report& r, Severity s, const char* code, const std::string& message) {
    r.issues.push_back({s, code, message});
}
const char* result_message(cgltf_result result) noexcept {
    switch (result) {
    case cgltf_result_success: return "success";
    case cgltf_result_data_too_short: return "model data is truncated or incomplete";
    case cgltf_result_unknown_format: return "unknown glTF/GLB format";
    case cgltf_result_invalid_json: return "invalid JSON document";
    case cgltf_result_invalid_gltf: return "invalid glTF structure";
    case cgltf_result_invalid_options: return "invalid parser options";
    case cgltf_result_file_not_found: return "model file could not be opened";
    case cgltf_result_io_error: return "model file could not be read or exceeds the input limit";
    case cgltf_result_out_of_memory: return "parser ran out of memory";
    case cgltf_result_legacy_gltf: return "legacy glTF is unsupported; glTF 2.0 is required";
    default: return "unknown glTF parser error";
    }
}

// Read only the selected model file. External buffers and URLs are never resolved.
cgltf_result bounded_file_read(const cgltf_memory_options*, const cgltf_file_options*,
                               const char* path, cgltf_size* size, void** data) {
    if (!path || !size || !data) return cgltf_result_invalid_options;
    *size = 0; *data = nullptr;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) return cgltf_result_file_not_found;
    const std::streampos end = input.tellg();
    if (end <= 0) return cgltf_result_data_too_short;
    const auto bytes = static_cast<std::uint64_t>(end);
    if (bytes > kMaximumModelFileBytes ||
        bytes > static_cast<std::uint64_t>(std::numeric_limits<cgltf_size>::max()))
        return cgltf_result_io_error;
    void* buffer = std::malloc(static_cast<std::size_t>(bytes));
    if (!buffer) return cgltf_result_out_of_memory;
    input.seekg(0, std::ios::beg);
    if (!input.read(static_cast<char*>(buffer), static_cast<std::streamsize>(bytes))) {
        std::free(buffer);
        return cgltf_result_io_error;
    }
    *size = static_cast<cgltf_size>(bytes);
    *data = buffer;
    return cgltf_result_success;
}
void bounded_file_release(const cgltf_memory_options*, const cgltf_file_options*, void* data) {
    std::free(data);
}
struct CgltfDeleter {
    void operator()(cgltf_data* p) const noexcept { if (p) cgltf_free(p); }
};
template <typename T>
bool checked_add(T a, T b, T& out) noexcept {
    if (b > std::numeric_limits<T>::max() - a) return false;
    out = a + b;
    return true;
}
void add_count(Report& r, std::size_t& target, std::size_t value, const char* code) {
    std::size_t result = 0;
    if (!checked_add(target, value, result)) {
        add_issue(r, Severity::Error, code, "Model statistics overflowed the supported size range");
        return;
    }
    target = result;
}
cgltf_size element_count(const cgltf_primitive& p, cgltf_size vertices) noexcept {
    return p.indices ? p.indices->count : vertices;
}
cgltf_size triangle_count(const cgltf_primitive& p, cgltf_size elements) noexcept {
    switch (p.type) {
    case cgltf_primitive_type_triangles: return elements / 3;
    case cgltf_primitive_type_triangle_strip:
    case cgltf_primitive_type_triangle_fan: return elements >= 3 ? elements - 2 : 0;
    default: return 0;
    }
}
} // namespace

bool Report::valid() const noexcept { return error_count() == 0; }
std::size_t Report::error_count() const noexcept {
    return static_cast<std::size_t>(std::count_if(issues.begin(), issues.end(),
        [](const Issue& i) { return i.severity == Severity::Error; }));
}

Report inspect(const fs::path& model_file) {
    Report report;
    try {
        std::error_code ec;
        const fs::file_status status = fs::symlink_status(model_file, ec);
        if (ec || status.type() == fs::file_type::not_found) {
            add_issue(report, Severity::Error, "FILE_NOT_FOUND", "Model file does not exist");
            return report;
        }
        if (fs::is_symlink(status)) {
            add_issue(report, Severity::Error, "SYMLINK_NOT_ALLOWED", "Model file must not be a symbolic link");
            return report;
        }
        if (!fs::is_regular_file(status)) {
            add_issue(report, Severity::Error, "NOT_A_FILE", "Model path is not a regular file");
            return report;
        }

        std::string extension = model_file.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension != ".gltf" && extension != ".glb") {
            add_issue(report, Severity::Error, "UNSUPPORTED_EXTENSION",
                      "Only .gltf and .glb model files are supported");
            return report;
        }
        const std::uintmax_t file_size = fs::file_size(model_file, ec);
        if (ec || file_size == 0) {
            add_issue(report, Severity::Error, "EMPTY_OR_UNREADABLE_FILE", "Model file is empty or unreadable");
            return report;
        }
        if (file_size > kMaximumModelFileBytes) {
            add_issue(report, Severity::Error, "FILE_TOO_LARGE", "Model file exceeds the 256 MiB inspection limit");
            return report;
        }

        cgltf_options options{};
        options.file.read = bounded_file_read;
        options.file.release = bounded_file_release;
        options.json_token_count = kMaximumJsonTokens;

        cgltf_data* raw = nullptr;
        const cgltf_result parsed = cgltf_parse_file(&options, model_file.string().c_str(), &raw);
        std::unique_ptr<cgltf_data, CgltfDeleter> data(raw);
        if (parsed != cgltf_result_success || !data) {
            add_issue(report, Severity::Error, "PARSE_FAILED", result_message(parsed));
            return report;
        }

        report.format = data->file_type == cgltf_file_type_glb ? "glb" : "gltf";

        // Validate parser-owned pointers and ranges before traversing model data.
        // This API never calls accessor unpack helpers or decodes untrusted buffers.
        const cgltf_result validation = cgltf_validate(data.get());
        if (validation != cgltf_result_success) {
            add_issue(report, Severity::Error, "GLTF_VALIDATION_FAILED", result_message(validation));
            return report;
        }
        if (!data->asset.version || std::string(data->asset.version) != "2.0") {
            add_issue(report, Severity::Error, "GLTF_VERSION_UNSUPPORTED",
                      "The model must declare glTF asset version 2.0");
            return report;
        }

        report.mesh_count = static_cast<std::size_t>(data->meshes_count);
        report.node_count = static_cast<std::size_t>(data->nodes_count);
        report.scene_count = static_cast<std::size_t>(data->scenes_count);
        report.skin_count = static_cast<std::size_t>(data->skins_count);
        report.material_count = static_cast<std::size_t>(data->materials_count);
        report.animation_count = static_cast<std::size_t>(data->animations_count);

        for (cgltf_size mi = 0; mi < data->meshes_count; ++mi) {
            const cgltf_mesh& mesh = data->meshes[mi];
            if (!mesh.primitives_count) {
                add_issue(report, Severity::Error, "MESH_WITHOUT_PRIMITIVES",
                          "Mesh " + std::to_string(mi) + " has no primitives");
                continue;
            }
            for (cgltf_size pi = 0; pi < mesh.primitives_count; ++pi) {
                const cgltf_primitive& primitive = mesh.primitives[pi];
                const cgltf_accessor* position = nullptr;
                for (cgltf_size ai = 0; ai < primitive.attributes_count; ++ai) {
                    const auto& attribute = primitive.attributes[ai];
                    if (attribute.type == cgltf_attribute_type_position) {
                        position = attribute.data;
                        break;
                    }
                }
                if (!position) {
                    add_issue(report, Severity::Error, "POSITION_ATTRIBUTE_MISSING",
                              "Mesh " + std::to_string(mi) + ", primitive " +
                              std::to_string(pi) + " has no POSITION attribute");
                    continue;
                }
                if (position->type != cgltf_type_vec3 ||
                    position->component_type != cgltf_component_type_r_32f) {
                    add_issue(report, Severity::Error, "POSITION_FORMAT_INVALID",
                              "POSITION must use FLOAT VEC3 data");
                    continue;
                }
                add_count(report, report.primitive_count, 1, "PRIMITIVE_COUNT_OVERFLOW");
                add_count(report, report.vertex_count, static_cast<std::size_t>(position->count),
                          "VERTEX_COUNT_OVERFLOW");
                const cgltf_size elements = element_count(primitive, position->count);
                add_count(report, report.triangle_count,
                          static_cast<std::size_t>(triangle_count(primitive, elements)),
                          "TRIANGLE_COUNT_OVERFLOW");
            }
        }

        for (cgltf_size si = 0; si < data->skins_count; ++si) {
            const cgltf_skin& skin = data->skins[si];
            if (!skin.joints_count) {
                add_issue(report, Severity::Error, "SKIN_WITHOUT_JOINTS",
                          "Skin " + std::to_string(si) + " has no joints");
                continue;
            }
            add_count(report, report.joint_count, static_cast<std::size_t>(skin.joints_count),
                      "JOINT_COUNT_OVERFLOW");
        }
        for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
            const cgltf_node& node = data->nodes[ni];
            if (node.skin && !node.mesh) {
                add_issue(report, Severity::Error, "SKIN_WITHOUT_MESH",
                          "Node " + std::to_string(ni) + " references a skin without a mesh");
            }
            if (node.skin && node.mesh)
                add_count(report, report.skinned_mesh_count, 1, "SKINNED_MESH_COUNT_OVERFLOW");
        }

        if (!report.mesh_count)
            add_issue(report, Severity::Error, "NO_MESHES", "No mesh was found in the model");
        if (!report.skin_count)
            add_issue(report, Severity::Warning, "NO_SKIN", "No skin/skeleton was found; the model may not be rigged");
        if (!report.skinned_mesh_count && report.skin_count)
            add_issue(report, Severity::Warning, "NO_SKINNED_MESH",
                      "The model declares skins but no node binds a skin to a mesh");
        if (!report.scene_count)
            add_issue(report, Severity::Warning, "NO_SCENES",
                      "No scene is declared; Studio may need to choose a root node");
    } catch (const fs::filesystem_error& e) {
        add_issue(report, Severity::Error, "FILESYSTEM_ERROR", e.what());
    } catch (const std::exception& e) {
        add_issue(report, Severity::Error, "INSPECTION_ERROR", e.what());
    } catch (...) {
        add_issue(report, Severity::Error, "UNKNOWN_ERROR", "Unknown model inspection error");
    }
    return report;
}
} // namespace kirin::model
