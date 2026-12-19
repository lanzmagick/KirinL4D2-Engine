#include "kirin/smd_validator.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: kirin_validate_smd <file.smd>\n";
        return 2;
    }
    const auto report = kirin::source::validate_smd_file(argv[1]);
    if (!report.valid) {
        std::cerr << "INVALID: " << report.message << '\n';
        return 1;
    }
    std::cout << "SMD v1 valid | bones: " << report.bone_count
              << " | triangles: " << report.triangle_count << '\n';
    return 0;
}
