# KirinL4D2-Engine

Enjin native C++ untuk KirinL4D2-Studio (Android). Matlamatnya ialah menyediakan
pipeline model karakter Left 4 Dead 2 secara offline dan menghasilkan ZIP untuk
alat ZIP→VPK milik pengguna.

## Status v0.3.1 - glTF/GLB payload validation

Sudah tersedia:
- C++17 / CMake static library dan shared library libkirin_l4d2_engine.so.
- C ABI versi 1 untuk GDExtension atau Android JNI adapter.
- Validator struktur addon dan ZIP32 builder.
- Parser glTF 2.0 dan GLB 2.0 serta pemeriksaan buffer BIN, data URI base64 dan
  external buffer lokal dalam folder model.
- Validasi POSITION, NORMAL, TEXCOORD_0, JOINTS_0/1, WEIGHTS_0/1 dan indices.
- Pemeriksaan index range, vertex weights, finite float, bounds geometri dan
  statistik mesh/skeleton.
- Had fail/payload 256 MiB, had JSON token dan 8 juta vertex.
- CLI kirin_model_inspect dan JSON report untuk Studio.
- Ujian payload GLTF/GLB, external buffer, index rosak dan path traversal.

Belum dilaksanakan: eksport SMD/QC, rig matching skeleton survivor, penukaran
material VTF/VMT, compiler Source MDL/VVD/VTX dan adapter Studio. Engine belum
mendakwa model mentah boleh terus dimainkan dalam L4D2.

## Build dan test desktop

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

## CLI

    ./build/kirin_validate /path/to/prepared-addon
    ./build/kirin_zip /path/to/prepared-addon /path/to/addon.zip
    ./build/kirin_model_inspect /path/to/model.glb

kirin_inspect_model_json() memberikan laporan geometri/skin. API addon dan ZIP
sedia ada kekal serasi melalui C ABI versi 1.

## Pembahagian repo

Engine: parser, pemeriksaan geometri, rigging/conversion dan pipeline Source.
Studio: UI Godot, file picker, import/preview 3D dan adapter GDExtension/JNI.

VPK kekal di luar skop. Kod/data proprietari Valve tidak perlu dimasukkan ke repo.
Lihat docs/ROADMAP.md dan docs/STUDIO_INTEGRATION.md.
