#include "kirin/smd_validator.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

namespace kirin::source {
namespace {
namespace fs = std::filesystem;
constexpr std::uintmax_t kMaxBytes = 512ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxLine = 64 * 1024;
constexpr std::size_t kMaxBones = 128;
constexpr std::size_t kMaxInfluences = 8;
constexpr std::size_t kMaxTriangles = 1'000'000;

bool read_line(std::ifstream& input, std::string& line, std::string& error) {
    if (!std::getline(input, line)) {
        error = "Unexpected end of SMD file";
        return false;
    }
    if (line.size() > kMaxLine) {
        error = "SMD line exceeds 64 KiB";
        return false;
    }
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}
bool next_non_empty(std::ifstream& input, std::string& line, std::string& error) {
    while (read_line(input, line, error)) {
        if (line.find_first_not_of(" \t") != std::string::npos) return true;
    }
    return false;
}
bool parse_node(const std::string& line, std::size_t expected, SmdBone& bone,
                std::string& error) {
    std::istringstream row(line);
    row.imbue(std::locale::classic());
    std::size_t id = 0;
    std::string name;
    int parent_id = -2;
    if (!(row >> id >> std::quoted(name) >> parent_id) ||
        id != expected || name.empty()) {
        error = "Malformed SMD node record";
        return false;
    }
    std::string extra;
    if (row >> extra) {
        error = "Unexpected fields in SMD node record";
        return false;
    }
    if (parent_id < -1) {
        error = "Invalid negative SMD parent ID";
        return false;
    }
    bone.id = id;
    bone.parent = parent_id;
    bone.name = std::move(name);
    return true;
}
bool validate_parents(const std::vector<SmdBone>& bones, std::string& error) {
    const auto count = bones.size();
    for (std::size_t id = 0; id < count; ++id) {
        const int parent = bones[id].parent;
        if (parent < -1 || parent >= static_cast<int>(count) ||
            parent == static_cast<int>(id)) {
            error = "SMD bone references an invalid parent ID";
            return false;
        }
    }
    std::vector<unsigned char> state(count, 0);
    const auto visit = [&](const auto& self, std::size_t id) -> bool {
        if (state[id] == 2) return true;
        if (state[id] == 1) {
            error = "SMD bone hierarchy contains a cycle";
            return false;
        }
        state[id] = 1;
        const int parent = bones[id].parent;
        if (parent >= 0 && !self(self, static_cast<std::size_t>(parent))) return false;
        state[id] = 2;
        return true;
    };
    for (std::size_t id = 0; id < count; ++id) {
        if (!visit(visit, id)) return false;
    }
    return true;
}
bool parse_pose(const std::string& line, std::size_t expected, SmdBone& bone,
                std::string& error) {
    std::istringstream row(line);
    row.imbue(std::locale::classic());
    std::size_t id = 0;
    double values[6]{};
    if (!(row >> id >> values[0] >> values[1] >> values[2]
              >> values[3] >> values[4] >> values[5]) || id != expected) {
        error = "Malformed SMD skeleton pose record";
        return false;
    }
    for (double value : values) {
        if (!std::isfinite(value)) {
            error = "SMD skeleton contains a non-finite transform";
            return false;
        }
    }
    std::string extra;
    if (row >> extra) {
        error = "Unexpected fields in SMD skeleton pose record";
        return false;
    }
    bone.translation = {values[0], values[1], values[2]};
    bone.rotation = {values[3], values[4], values[5]};
    return true;
}
bool parse_vertex(const std::string& line, std::size_t bones, std::string& error) {
    std::istringstream row(line);
    row.imbue(std::locale::classic());
    int legacy_bone = -1;
    double values[8]{};
    std::size_t links = 0;
    if (!(row >> legacy_bone >> values[0] >> values[1] >> values[2]
              >> values[3] >> values[4] >> values[5] >> values[6] >> values[7] >> links)) {
        error = "Malformed SMD vertex record";
        return false;
    }
    for (double value : values) {
        if (!std::isfinite(value)) {
            error = "SMD vertex contains a non-finite value";
            return false;
        }
    }
    if (legacy_bone < 0 || static_cast<std::size_t>(legacy_bone) >= bones ||
        links > kMaxInfluences) {
        error = "SMD vertex contains an invalid legacy bone or influence count";
        return false;
    }
    double weight_sum = 0.0;
    for (std::size_t index = 0; index < links; ++index) {
        int bone = -1;
        double weight = 0.0;
        if (!(row >> bone >> weight) || bone < 0 ||
            static_cast<std::size_t>(bone) >= bones ||
            !std::isfinite(weight) || weight <= 0.0) {
            error = "SMD vertex contains an invalid bone influence";
            return false;
        }
        weight_sum += weight;
    }
    if (links > 0 && (!std::isfinite(weight_sum) || std::fabs(weight_sum - 1.0) > 0.01)) {
        error = "SMD vertex weights do not sum to approximately 1.0";
        return false;
    }
    std::string extra;
    if (row >> extra) {
        error = "Unexpected fields in SMD vertex record";
        return false;
    }
    return true;
}
}

SmdValidationReport validate_smd_file(const fs::path& path, bool require_triangles) {
    SmdValidationReport report;
    try {
        std::error_code ec;
        const auto status = fs::symlink_status(path, ec);
        if (ec || status.type() == fs::file_type::not_found) {
            report.message = "SMD file does not exist";
            return report;
        }
        if (fs::is_symlink(status) || !fs::is_regular_file(status)) {
            report.message = "SMD must be a regular non-symlink file";
            return report;
        }
        const auto size = fs::file_size(path, ec);
        if (ec || size == 0 || size > kMaxBytes) {
            report.message = "SMD is empty, unreadable or exceeds 512 MiB";
            return report;
        }

        std::ifstream input(path, std::ios::binary);
        if (!input) {
            report.message = "Cannot open SMD file";
            return report;
        }
        input.imbue(std::locale::classic());
        std::string line;
        std::string error;

        if (!read_line(input, line, error) || line != "version 1") {
            report.message = error.empty() ? "SMD must begin with version 1" : error;
            return report;
        }
        if (!next_non_empty(input, line, error) || line != "nodes") {
            report.message = error.empty() ? "SMD nodes section is missing" : error;
            return report;
        }

        while (true) {
            if (!next_non_empty(input, line, error)) {
                report.message = error;
                return report;
            }
            if (line == "end") break;
            if (report.bones.size() >= kMaxBones) {
                report.message = "SMD exceeds the 128-bone limit";
                return report;
            }
            SmdBone bone;
            if (!parse_node(line, report.bones.size(), bone, error)) {
                report.message = error;
                return report;
            }
            report.bones.push_back(std::move(bone));
        }
        if (report.bones.empty()) {
            report.message = "SMD nodes section contains no bones";
            return report;
        }
        if (!validate_parents(report.bones, error)) {
            report.message = error;
            return report;
        }
        report.bone_count = report.bones.size();

        if (!next_non_empty(input, line, error) || line != "skeleton") {
            report.message = error.empty() ? "SMD skeleton section is missing" : error;
            return report;
        }
        if (!next_non_empty(input, line, error) || line != "time 0") {
            report.message = error.empty() ? "SMD reference pose time 0 is missing" : error;
            return report;
        }
        for (std::size_t bone = 0; bone < report.bone_count; ++bone) {
            if (!next_non_empty(input, line, error) ||
                !parse_pose(line, bone, report.bones[bone], error)) {
                report.message = error.empty() ? "SMD skeleton pose is incomplete" : error;
                return report;
            }
        }
        if (!next_non_empty(input, line, error) || line != "end") {
            report.message = error.empty() ? "SMD skeleton terminator is missing" : error;
            return report;
        }
        if (!next_non_empty(input, line, error) || line != "triangles") {
            report.message = error.empty() ? "SMD triangles section is missing" : error;
            return report;
        }

        while (true) {
            if (!next_non_empty(input, line, error)) {
                report.message = error;
                return report;
            }
            if (line == "end") break;
            if (line.size() > 256) {
                report.message = "SMD material name exceeds 256 characters";
                return report;
            }
            for (int vertex = 0; vertex < 3; ++vertex) {
                if (!next_non_empty(input, line, error) ||
                    !parse_vertex(line, report.bone_count, error)) {
                    report.message = error.empty() ? "SMD triangle is incomplete" : error;
                    return report;
                }
            }
            ++report.triangle_count;
            if (report.triangle_count > kMaxTriangles) {
                report.message = "SMD exceeds the one-million-triangle limit";
                return report;
            }
        }
        if (require_triangles && report.triangle_count == 0) {
            report.message = "SMD contains no triangle geometry";
            return report;
        }
        while (std::getline(input, line)) {
            if (line.find_first_not_of(" \t\r") != std::string::npos) {
                report.message = "Unexpected content after SMD end marker";
                return report;
            }
        }
        if (input.bad()) {
            report.message = "I/O error while reading SMD";
            return report;
        }
        report.valid = true;
        report.message = "SMD v1 structure is valid";
        return report;
    } catch (const fs::filesystem_error& exception) {
        report.message = exception.what();
    } catch (const std::exception& exception) {
        report.message = exception.what();
    } catch (...) {
        report.message = "Unknown SMD validation failure";
    }
    return report;
}
} // namespace kirin::source
