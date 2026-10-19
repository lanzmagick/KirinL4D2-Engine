#include "kirin/zip.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: kirin_zip <prepared-addon-directory> <output.zip>\n";
        return 2;
    }
    try {
        const fs::path root = fs::canonical(argv[1]);
        const fs::path output = fs::absolute(argv[2]).lexically_normal();
        if (!fs::is_directory(root)) {
            std::cerr << "Input is not a directory\n";
            return 2;
        }
        const auto relative_output = output.lexically_relative(root);
        if (!relative_output.empty() && *relative_output.begin() != "..") {
            std::cerr << "Output ZIP cannot be inside the input directory\n";
            return 2;
        }
        std::vector<kirin::zip::Entry> entries;
        for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
            if (fs::is_symlink(it->symlink_status())) {
                std::cerr << "Symlink not permitted: " << it->path() << "\n";
                return 2;
            }
            if (it->is_regular_file()) {
                entries.push_back({it->path(), it->path().lexically_relative(root).generic_string()});
            }
        }
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.archive_path < b.archive_path;
        });
        if (entries.empty()) {
            std::cerr << "Nothing to package\n";
            return 2;
        }
        std::string error;
        if (!kirin::zip::write_archive(entries, output, error)) {
            std::cerr << "ZIP failed: " << error << "\n";
            return 1;
        }
        std::cout << "ZIP ready: " << output << " (" << entries.size() << " files)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
