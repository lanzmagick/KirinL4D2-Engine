#include "kirin/c_api.h"

#include "kirin/addon_validator.hpp"
#include "kirin/engine.hpp"
#include "kirin/zip.hpp"

#include <filesystem>
#include <algorithm>
#include <exception>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

static_assert(kirin::kEngineApiVersion == KIRIN_ENGINE_API_VERSION,
              "The C ABI version must match the native Engine API version");

namespace {
namespace fs = std::filesystem;

void write_message(char* destination, size_t capacity, const std::string& message) noexcept {
    if (destination == nullptr || capacity == 0) return;
    const size_t count = message.size() < capacity - 1 ? message.size() : capacity - 1;
    if (count != 0) destination[0] = '\0';
    for (size_t i = 0; i < count; ++i) destination[i] = message[i];
    destination[count] = '\0';
}

std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (ch < 0x20) {
                static const char hex[] = "0123456789abcdef";
                out << "\\u00" << hex[(ch >> 4) & 0x0f] << hex[ch & 0x0f];
            } else {
                out << static_cast<char>(ch);
            }
        }
    }
    return out.str();
}

std::string report_json(const kirin::addon::Report& report) {
    std::ostringstream out;
    out << "{\"valid\":" << (report.valid() ? "true" : "false")
        << ",\"model_count\":" << report.model_count
        << ",\"material_count\":" << report.material_count
        << ",\"error_count\":" << report.error_count()
        << ",\"issues\":[";
    for (size_t i = 0; i < report.issues.size(); ++i) {
        const auto& issue = report.issues[i];
        if (i != 0) out << ',';
        out << "{\"severity\":\""
            << (issue.severity == kirin::addon::Severity::Error ? "error" : "warning")
            << "\",\"code\":\"" << json_escape(issue.code)
            << "\",\"message\":\"" << json_escape(issue.message) << "\"}";
    }
    out << "]}";
    return out.str();
}

bool path_is_inside(const fs::path& child, const fs::path& parent) {
    const fs::path relative = child.lexically_relative(parent);
    if (relative.empty() || relative.is_absolute()) return false;
    const auto first = *relative.begin();
    return first != "..";
}

kirin_status package_error(kirin_status status, char* error, size_t error_capacity,
                           const std::string& message) noexcept {
    write_message(error, error_capacity, message);
    return status;
}
} // namespace

extern "C" {

int kirin_api_version(void) {
    return KIRIN_ENGINE_API_VERSION;
}

const char* kirin_engine_version(void) {
    return kirin::engine_version();
}

kirin_status kirin_validate_addon_json(
    const char* addon_directory,
    char* output,
    size_t output_capacity,
    size_t* required_capacity,
    char* error,
    size_t error_capacity) {
    if (required_capacity != nullptr) *required_capacity = 0;
    if (error != nullptr && error_capacity > 0) error[0] = '\0';
    if (addon_directory == nullptr || addon_directory[0] == '\0' ||
        required_capacity == nullptr || (output == nullptr && output_capacity != 0)) {
        write_message(error, error_capacity, "Invalid addon directory or output buffer");
        return KIRIN_STATUS_INVALID_ARGUMENT;
    }

    try {
        const auto report = kirin::addon::inspect(fs::path(addon_directory));
        const std::string json = report_json(report);
        const size_t needed = json.size() + 1;
        if (required_capacity != nullptr) *required_capacity = needed;
        if (output == nullptr || output_capacity < needed) {
            return KIRIN_STATUS_BUFFER_TOO_SMALL;
        }
        write_message(output, output_capacity, json);
        return report.valid() ? KIRIN_STATUS_OK : KIRIN_STATUS_VALIDATION_FAILED;
    } catch (const std::exception& exception) {
        write_message(error, error_capacity, exception.what());
        return KIRIN_STATUS_INTERNAL_ERROR;
    } catch (...) {
        write_message(error, error_capacity, "Unknown native engine error");
        return KIRIN_STATUS_INTERNAL_ERROR;
    }
}

kirin_status kirin_build_addon_zip(
    const char* addon_directory,
    const char* output_zip,
    char* error,
    size_t error_capacity) {
    if (error != nullptr && error_capacity > 0) error[0] = '\0';
    if (addon_directory == nullptr || addon_directory[0] == '\0' ||
        output_zip == nullptr || output_zip[0] == '\0') {
        return package_error(KIRIN_STATUS_INVALID_ARGUMENT, error, error_capacity,
                             "Addon directory and output ZIP path are required");
    }

    try {
        const fs::path input_root(addon_directory);
        if (fs::is_symlink(fs::symlink_status(input_root))) {
            return package_error(KIRIN_STATUS_VALIDATION_FAILED, error, error_capacity,
                                 "Addon root must not be a symbolic link");
        }
        const fs::path root = fs::canonical(input_root);
        if (!fs::is_directory(root)) {
            return package_error(KIRIN_STATUS_IO_ERROR, error, error_capacity,
                                 "Addon path is not a directory");
        }
        const fs::path destination = fs::weakly_canonical(fs::absolute(fs::path(output_zip)));
        if (path_is_inside(destination, root)) {
            return package_error(KIRIN_STATUS_INVALID_ARGUMENT, error, error_capacity,
                                 "Output ZIP must be outside the addon directory");
        }

        const auto report = kirin::addon::inspect(root);
        if (!report.valid()) {
            return package_error(KIRIN_STATUS_VALIDATION_FAILED, error, error_capacity,
                                 "Addon validation failed; call kirin_validate_addon_json for details");
        }

        std::vector<kirin::zip::Entry> entries;
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            const auto status = entry.symlink_status();
            if (fs::is_symlink(status)) {
                return package_error(KIRIN_STATUS_VALIDATION_FAILED, error, error_capacity,
                                     "Symbolic links are not supported in addon packages");
            }
            if (fs::is_directory(status)) continue;
            if (!fs::is_regular_file(status)) {
                return package_error(KIRIN_STATUS_VALIDATION_FAILED, error, error_capacity,
                                     "Addon contains an unsupported filesystem entry");
            }
            const fs::path relative = entry.path().lexically_relative(root);
            entries.push_back({entry.path(), relative.generic_string()});
        }
        std::sort(entries.begin(), entries.end(), [](const auto& left, const auto& right) {
            return left.archive_path < right.archive_path;
        });

        std::string zip_error;
        if (!kirin::zip::write_archive(entries, destination, zip_error)) {
            return package_error(KIRIN_STATUS_IO_ERROR, error, error_capacity, zip_error);
        }
        return KIRIN_STATUS_OK;
    } catch (const fs::filesystem_error& exception) {
        return package_error(KIRIN_STATUS_IO_ERROR, error, error_capacity, exception.what());
    } catch (const std::exception& exception) {
        return package_error(KIRIN_STATUS_INTERNAL_ERROR, error, error_capacity, exception.what());
    } catch (...) {
        return package_error(KIRIN_STATUS_INTERNAL_ERROR, error, error_capacity,
                             "Unknown native engine error");
    }
}

} // extern "C"
