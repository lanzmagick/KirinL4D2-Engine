# KirinL4D2-Engine

Enjin native C++ untuk **KirinL4D2-Studio** (Android). Sasaran akhirnya ialah
membantu penyediaan model karakter Left 4 Dead 2 secara offline dan menghasilkan
**ZIP**, bukan VPK.

## Status v0.2 - validator + ZIP builder + C ABI

Sudah tersedia:
- C++17 / CMake static library dan shared library `libkirin_l4d2_engine.so`.
- C ABI versi 1 untuk panggilan daripada GDExtension atau Android JNI adapter.
- Validator struktur addon melalui API dan CLI `kirin_validate`.
- ZIP32 builder untuk direktori addon yang telah disiapkan.
- Perlindungan path traversal, symlink dan nama fail bertindih tanpa mengira huruf besar/kecil.
- Unit tests untuk ZIP, validator dan shared C API.

**Belum dilaksanakan:** import GLB/glTF/FBX/OBJ/VRM di Engine, auto body detection,
auto rigging, skinning, conversion VTF/VMT, compilation MDL/VVD/VTX dan adapter
Studio GDExtension/Android. ZIP hanya membungkus fail addon yang sudah siap;
validator menyemak struktur, bukan kesahihan kandungan binari atau kebolehmainan.

## Build dan test desktop

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Build Android ARM64

Lihat [`docs/STUDIO_INTEGRATION.md`](docs/STUDIO_INTEGRATION.md) untuk arahan
membina shared library menggunakan Android NDK dan kontrak panggilan Studio.

## CLI

```sh
./build/kirin_validate /path/to/prepared-addon
./build/kirin_zip /path/to/prepared-addon /path/to/addon.zip
```

API native disediakan dalam `include/kirin/c_api.h`. Studio perlu memeriksa
`kirin_api_version()` dahulu, memanggil `kirin_validate_addon_json()` untuk laporan,
dan hanya memanggil `kirin_build_addon_zip()` apabila perlu menghasilkan ZIP.

## Pembahagian repo

- **Engine** (repo ini): API native, pemeriksaan addon, ZIP dan seterusnya pipeline
  pemprosesan model/compiler Source.
- **Studio**: UI Godot, file picker, import/preview 3D dan adapter GDExtension/JNI.

VPK kekal di luar skop kerana pengguna mempunyai alat ZIP→VPK sendiri. Kod/data
proprietari Valve tidak perlu dimasukkan ke repo.

Lihat [`docs/ROADMAP.md`](docs/ROADMAP.md) dan
[`docs/STUDIO_INTEGRATION.md`](docs/STUDIO_INTEGRATION.md).
