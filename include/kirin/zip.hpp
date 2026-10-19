#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace kirin::zip {
struct Entry {
    std::filesystem::path source;
    std::string archive_path; // slash-separated, relative path in the ZIP
};

// Writes an uncompressed ZIP32. Does not compile or validate Source model assets.
bool write_archive(const std::vector<Entry>& entries,
                   const std::filesystem::path& destination,
                   std::string& error);
}
