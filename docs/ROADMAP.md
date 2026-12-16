# Roadmap KirinL4D2-Engine

1. **v0.1 - asas engine**: C++17, CMake, ZIP archive, tests dan profil survivor.
2. **v0.2 - pemeriksaan addon**: addoninfo, asset path, material references dan laporan validation.
3. **v0.3 - model inspection**: metadata glTF/GLB, mesh, primitive, node dan skeleton.
4. **v0.4 - rig matching**: retarget skeleton dengan template survivor dan test pose.
5. **v0.5 - pipeline Source model**: penjana QC/SMD/material dan proof-of-concept MDL/VVD/VTX.
6. **v0.6 - Studio integration**: GDExtension / Android bridge, progress, errors dan output ZIP.
7. **v1.0 - playable validation**: uji arms, material, animasi dan load sebenar dalam L4D2.

**Skop kekal:** ZIP builder bukan compiler Source. VPK di luar skop kerana pengguna
mempunyai alat ZIP→VPK sendiri.

## Status v0.1 dan v0.2
- [x] C++17 / CMake static library dan shared library.
- [x] ZIP32 builder dengan path traversal, symlink dan collision checks.
- [x] Validator struktur addon dan CLI.
- [x] C ABI versi 1.
- [x] Ujian ZIP, validator dan shared C API.

## Status v0.3 - 16 Disember 2026
- [x] Parser glTF 2.0 dan GLB 2.0 melalui cgltf v1.15 yang dipinkan.
- [x] Validasi struktur parser sebelum membaca metadata model.
- [x] Statistik mesh, primitive, vertex, triangle, node, scene, skin, joint,
      material dan animation.
- [x] Pemeriksaan format POSITION dan amaran model tanpa skeleton/scene.
- [x] Had fail 256 MiB, had token JSON dan tiada muatan external buffer/network.
- [x] C API JSON dan CLI khusus untuk model inspection.
- [x] Fixture glTF/GLB, JSON rosak, versi tidak disokong dan C API.
- [ ] Uji sampel model sebenar daripada workflow Studio.
- [ ] Baca/semak payload buffer dan accessor bounds termasuk external/data URI.
- [ ] Import geometri untuk preview Studio.
- [ ] Build/test shared library ARM64 menggunakan Android NDK.

## Fasa seterusnya
1. Uji model sebenar yang digunakan Studio dan tambah fixture regression.
2. Laksanakan pembacaan buffer terkawal dan pemeriksaan bounds accessor.
   Jangan unpack sparse accessor sebelum semua index/range disahkan.
3. Tambah adapter di repo Studio selepas C API diuji daripada native host.
4. Kekalkan C ABI v1 untuk fungsi tambahan yang serasi.

## Keselamatan dan had
Parser tidak memuatkan URL atau external buffer. Binary buffer tidak dibaca dan
tidak di-unpack. cgltf_validate() dipanggil sebelum metadata diakses dan fungsi
accessor unpack tidak digunakan. Had fail/token mengurangkan risiko penggunaan
memori berlebihan, tetapi tidak menggantikan fuzzing dan ujian model sebenar.
