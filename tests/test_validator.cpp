#include "kirin/addon_validator.hpp"
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
static void put(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << "dummy data";
}
int main() {
    const fs::path root = fs::temp_directory_path() / "kirin_l4d2_addon_validator_test";
    fs::remove_all(root);
    fs::create_directories(root);
    if (kirin::addon::inspect(root).valid()) return 1;
    put(root / "addoninfo.txt");
    put(root / "models/survivors/survivor_mechanic.mdl");
    if (kirin::addon::inspect(root).valid()) return 2;
    put(root / "models/survivors/survivor_mechanic.vvd");
    put(root / "models/survivors/survivor_mechanic.dx90.vtx");
    put(root / "materials/models/survivors/anime/body.vmt");
    const auto ok = kirin::addon::inspect(root);
    if (!ok.valid() || ok.model_count != 1 || ok.material_count != 1) return 3;
#if defined(_WIN32)
    // NTFS is normally case-insensitive, so use a distinct uppercase extension
    // fixture to verify that the validator still recognises Source model files.
    put(root / "models/survivors/SURVIVOR_OTHER.MDL");
#else
    put(root / "models/survivors/SURVIVOR_MECHANIC.MDL");
#endif
    const auto collision = kirin::addon::inspect(root);
    if (collision.valid()) return 4;
    fs::remove_all(root);
    return 0;
}
