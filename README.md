# KirinL4D2-Engine

Enjin native C++ untuk KirinL4D2-Studio (Android). Sasaran akhirnya ialah
membantu penyediaan model karakter Left 4 Dead 2 secara offline dan menghasilkan
ZIP, bukan VPK.

## Status v0.3.0 - glTF/GLB metadata inspector

Sudah tersedia:
- C++17 / CMake static library dan shared library libkirin_l4d2_engine.so.
- C ABI versi 1 untuk GDExtension atau Android JNI adapter.
- Validator struktur addon dan ZIP32 builder.
- Pemeriksa metadata glTF 2.0 dan GLB 2.0 melalui API native dan CLI.
- Statistik mesh, primitive, vertex, triangle, node, scene, skin, joint, material
  dan animation.
- Had saiz fail model 256 MiB, had token JSON, penolakan symlink dan validasi
  struktur sebelum metadata model dibaca.
- Ujian untuk glTF/GLB, JSON rosak, versi tidak disokong dan C API.

**Belum dilaksanakan:** pembacaan/dekod buffer binari, preview/import mesh,
FBX/OBJ/VRM, auto body detection, auto rigging, skinning, conversion VTF/VMT,
compilation MDL/VVD/VTX dan adapter Studio GDExtension/Android. Pemeriksa model
ini membaca metadata sahaja; ia tidak membuktikan geometri binari lengkap atau
model boleh dimainkan.

## Build dan test desktop

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

## CLI

    ./build/kirin_validate /path/to/prepared-addon
    ./build/kirin_zip /path/to/prepared-addon /path/to/addon.zip
    ./build/kirin_model_inspect /path/to/model.glb

API native disediakan dalam include/kirin/c_api.h. Studio memeriksa
kirin_api_version(), memanggil kirin_inspect_model_json() untuk laporan model,
kirin_validate_addon_json() untuk semakan addon dan kirin_build_addon_zip()
untuk menghasilkan ZIP.

## Pembahagian repo

- Engine: API native, pemeriksaan model/addon, ZIP dan pipeline Source masa depan.
- Studio: UI Godot, file picker, import/preview 3D dan adapter GDExtension/JNI.

VPK kekal di luar skop kerana pengguna mempunyai alat ZIP→VPK sendiri. Kod/data
proprietari Valve tidak perlu dimasukkan ke repo.
Lihat docs/ROADMAP.md dan docs/STUDIO_INTEGRATION.md.
