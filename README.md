# KirinL4D2-Engine

Enjin native C++ untuk projek **KirinL4D2-Studio** (Android). Sasaran akhir ialah membantu penyediaan model karakter Left 4 Dead 2 secara offline dan menghasilkan **ZIP**, bukan VPK.

## Status v0.1 - asas enjin

Sudah dilaksanakan:
- CMake / C++17 yang boleh dibina dan diuji di desktop.
- Pembungkus ZIP format STORE (tanpa compression) untuk direktori addon yang **telah disiapkan**.
- Pemeriksaan laluan fail ZIP untuk menghalang absolute path, path traversal dan nama duplikat.
- Profil nama lapan survivor dalam `data/survivors.json`.

**Belum dilaksanakan:** import FBX/OBJ/VRM, auto body detection, auto rigging, skinning, conversion VTF/VMT, compilation MDL/VVD/VTX, first-person arms, integrasi Godot, binaan APK/Android NDK. Jangan anggap ZIP yang dihasilkan automatik sesuai dimainkan. CLI hanya membungkus fail addon yang telah siap.

## Bina dan uji

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Bungkus addon sedia ada

```sh
./build/kirin_zip /path/to/addon_folder /path/to/output.zip
```

Direktori addon boleh mengandungi `addoninfo.txt`, `models/`, `materials/` dan fail lain yang relevan. ZIP mengekalkan struktur direktori relatif. Ia **tidak** memproses model mentah, menjalankan compiler Source atau membina VPK.

## Pembahagian repo
- **Engine** (repo ini): pemprosesan model, compiler Source (masa depan), validator, ZIP.
- **Studio**: antaramuka Godot, import dan 3D preview, pemilihan survivor.

Sasaran integrasi: API native berkunci versi (GDExtension atau Android bridge), tanpa Python runtime wajib. Kod dan data proprietari Valve tidak perlu dimasukkan ke repo.

Lihat `docs/ROADMAP.md` untuk pelan pembangunan.


## v0.2: Validator struktur addon

`kirin_validate` menjalankan semakan asas sebelum ZIP dihantar ke alat ZIP→VPK milik pengguna.

```sh
./build/kirin_validate /path/to/prepared-addon
./build/kirin_zip /path/to/prepared-addon /path/to/addon.zip
```

Validator menyemak:
- `addoninfo.txt` pada root.
- Sekurang-kurangnya satu `.mdl` dalam `models/`, beserta `.vvd` dan varian `.vtx`.
- Laluan symlink dan nama bertindih yang hanya berbeza huruf besar/kecil.
- Amaran jika fail `.vmt` tiada.

**Had:** Semakan ini struktur sahaja. Ia tidak membuktikan fail binari Source betul, rig/animasi sesuai atau addon boleh dimainkan. Validator masih CLI desktop; Android bridge belum dibina. ZIP builder sedia ada masih boleh digunakan secara bebas, jadi jalankan validator dahulu.
