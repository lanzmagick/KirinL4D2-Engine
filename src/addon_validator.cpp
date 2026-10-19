#include "kirin/addon_validator.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace kirin::addon {
namespace {
namespace fs = std::filesystem;
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}
bool ends(const std::string& s, const std::string& x) {
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}
void add(Report& r, Severity severity, const std::string& code, const std::string& message) {
    r.issues.push_back({severity, code, message});
}
}

bool Report::valid() const noexcept { return error_count() == 0; }
std::size_t Report::error_count() const noexcept {
    return static_cast<std::size_t>(std::count_if(issues.begin(), issues.end(),
        [](const Issue& i) { return i.severity == Severity::Error; }));
}
Report inspect(const std::filesystem::path& root) {
    Report report;
    namespace fs = std::filesystem;
    try {
        if (fs::is_symlink(fs::symlink_status(root))) {
            add(report, Severity::Error, "ROOT_SYMLINK", "Symlink root is unsupported");
            return report;
        }
        if (!fs::is_directory(root)) {
            add(report, Severity::Error, "NOT_DIRECTORY", "Addon path is not a directory");
            return report;
        }
        std::set<std::string> files;
        std::vector<std::string> models;
        for (const auto& entry : fs::recursive_directory_iterator(root)) {
            const auto relative = entry.path().lexically_relative(root).generic_string();
            if (entry.is_symlink()) {
                add(report, Severity::Error, "SYMLINK", "Unsupported symbolic link: " + relative);
                continue;
            }
            if (entry.is_directory()) continue;
            if (!entry.is_regular_file()) {
                add(report, Severity::Error, "SPECIAL_FILE", "Unsupported file: " + relative);
                continue;
            }
            const auto name = lower(relative);
            if (name.empty() || name[0] == '/' || name.find('\\') != std::string::npos) {
                add(report, Severity::Error, "BAD_PATH", "Invalid filename: " + relative);
                continue;
            }
            if (!files.insert(name).second)
                add(report, Severity::Error, "CASE_COLLISION", "Case-insensitive filename collision: " + relative);
            if (name.rfind("models/", 0) == 0 && ends(name, ".mdl")) {
                models.push_back(name.substr(0, name.size() - 4));
                ++report.model_count;
            }
            if (name.rfind("materials/", 0) == 0 && ends(name, ".vmt"))
                ++report.material_count;
        }
        if (!files.count("addoninfo.txt"))
            add(report, Severity::Error, "MISSING_ADDONINFO", "Missing addoninfo.txt at addon root");
        if (models.empty())
            add(report, Severity::Error, "NO_MODELS", "No .mdl found in models/");
        for (const auto& stem : models) {
            if (!files.count(stem + ".vvd"))
                add(report, Severity::Error, "MISSING_VVD", "Missing .vvd for " + stem + ".mdl");
            bool vtx_found = false;
            for (const auto& p : files)
                if (p.rfind(stem + ".", 0) == 0 && ends(p, ".vtx"))
                    vtx_found = true;
            if (!vtx_found)
                add(report, Severity::Error, "MISSING_VTX", "Missing .vtx for " + stem + ".mdl");
        }
        if (!report.material_count)
            add(report, Severity::Warning, "NO_VMT", "No VMT files; might be using stock materials");
    } catch (const fs::filesystem_error& e) {
        add(report, Severity::Error, "FILESYSTEM", e.what());
    }
    return report;
}
}
