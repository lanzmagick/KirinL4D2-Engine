#include "kirin/engine.hpp"
#include "kirin/zip.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main() {
    const fs::path root = fs::temp_directory_path() / "kirin_zip_test";
    fs::remove_all(root);
    fs::create_directories(root / "models");
    const fs::path source = root / "models" / "model.txt";
    { std::ofstream out(source, std::ios::binary); out << "hello kirin"; }
    const fs::path archive = root / "test.zip";
    std::string error;
    const kirin::zip::Entry entry{source, "models/model.txt"};
    if (kirin::kEngineApiVersion != 1) {
        std::cerr << "Unexpected C ABI version: " << kirin::kEngineApiVersion << '\n';
        return 6;
    }
    if (!kirin::zip::write_archive({entry}, archive, error)) return 1;
    std::ifstream in(archive, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() < 22 || bytes[0] != 'P' || bytes[1] != 'K' ||
        bytes[2] != 3 || bytes[3] != 4) return 2;
    if (kirin::zip::write_archive({entry, entry}, archive, error)) return 3;
    if (kirin::zip::write_archive({{source, "../escape.txt"}}, archive, error)) return 4;
    if (kirin::zip::write_archive({{source, "/absolute.txt"}}, archive, error)) return 5;
    in.close();
    std::error_code cleanup_error;
    fs::remove_all(root, cleanup_error);
    if (cleanup_error) {
        std::cerr << "ZIP test cleanup failed: " << cleanup_error.message() << '\n';
        return 7;
    }
    return 0;
}
