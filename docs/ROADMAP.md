# Roadmap KirinL4D2-Engine

1. v0.1 - asas engine: C++17, CMake, ZIP archive, tests dan profil survivor.
2. v0.2 - pemeriksaan addon: addoninfo, asset path, material references dan validation.
3. v0.3 - import asas model: parser glTF/GLB, muatan binari, mesh, skin dan accessor checks.
4. v0.4 - rig matching: retarget skeleton dengan template survivor dan test pose.
5. v0.5 - pipeline Source model: SMD/QC export, material prep dan integrasi studiomdl.
6. v0.6 - Studio integration: GDExtension / Android bridge, progress, errors dan output ZIP.
7. v1.0 - playable validation: uji arms, material, animasi dan load sebenar dalam L4D2.

Skop kekal: ZIP builder bukan compiler Source. VPK di luar skop kerana pengguna
mempunyai alat ZIP→VPK sendiri.

## Status v0.1 dan v0.2
- [x] C++17 / CMake static dan shared library.
- [x] ZIP32 builder dengan path traversal, symlink dan collision checks.
- [x] Validator struktur addon dan CLI.
- [x] C ABI versi 1 dan ujian ZIP/validator/C API.

## Status v0.3.1 - 16 Disember 2026
- [x] Parser glTF 2.0 dan GLB 2.0 melalui cgltf v1.15.
- [x] Muat buffer BIN, base64 data URI dan external buffer relatif yang selamat.
- [x] Halang URL, absolute path, path traversal dan symlink external buffer.
- [x] Semak POSITION, NORMAL, TEXCOORD_0, JOINTS/WEIGHTS dan indices.
- [x] Semak finite values, vertex/index bounds, skin joint references dan weights.
- [x] Kira bounds geometri, vertex, index, triangle dan jumlah buffer.
- [x] C API JSON, CLI dan fixture GLTF/GLB/external buffer/index/path traversal.
- [ ] Uji sampel model sebenar daripada workflow Studio.
- [ ] Tambah ujian sparse accessor dan normalized integer formats.
- [ ] Eksport mesh/skeleton kepada SMD dan penjanaan QC.
- [ ] Bina template rig survivor dan proses retarget dengan test pose.

## Fasa seterusnya - masih dalam Engine
1. Tambah eksport SMD/QC untuk geometry dan skeleton yang telah disahkan.
2. Tambah mapping skeleton survivor berasaskan template dan ujian pose.
3. Tambah material manifest dan laluan VTF/VMT tanpa aset Valve.
4. Sediakan integrasi compiler Source menggunakan toolchain luaran yang sah.
5. Hanya selepas pipeline Engine lengkap dan diuji, mula adapter Studio.

## Keselamatan dan had
External buffer hanya dibaca dari folder model; tiada URL/network request.
Saiz sumber/payload dan jumlah float decode dihadkan. Symlink dan laluan keluar
folder ditolak. Importer masih perlu diuji dengan model sebenar dan fuzzing.
