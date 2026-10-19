#include "kirin/addon_validator.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: kirin_validate <prepared-addon-folder>\n";
        return 2;
    }
    const auto report = kirin::addon::inspect(argv[1]);
    for (const auto& i : report.issues)
        std::cout << (i.severity == kirin::addon::Severity::Error ? "ERROR " : "WARN  ")
                  << i.code << ": " << i.message << "\n";
    std::cout << "Models: " << report.model_count << " | Materials: "
              << report.material_count << " | Errors: " << report.error_count() << "\n";
    return report.valid() ? 0 : 1;
}
