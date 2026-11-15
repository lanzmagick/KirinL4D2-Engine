# Roadmap (cadangan, bukan status siap)

1. **v0.1 - asas engine**: C++17, CMake, command line ZIP archive, tests, profil survivor. Tiada compiler L4D2 lagi.
2. **v0.2 - pemeriksaan aset**: addoninfo, asset path, material references, laporan validation sebelum export.
3. **v0.3 - import model**: GLB/glTF, mesh inspection, skeleton inspection, ARM64 Android cross-build.
4. **v0.4 - rig matching**: retarget skeleton dengan template survivor dan test pose, bukan janji keserasian automatik 100%.
5. **v0.5 - pipeline Source model**: penjana QC/SMD/material, proof-of-concept compile MDL/VVD/VTX. Semak lesen/alatan pihak ketiga dan uji Android.
6. **v0.6 - Studio integration**: C++ GDExtension / Android bridge, progress, errors, output ZIP.
7. **v1.0 - playable validation**: uji first-person arms, material, animasi dan load sebenar dalam L4D2.

**Nota:** ZIP builder bukan compiler Source. VPK sengaja di luar skop kerana pengguna mempunyai alat ZIP→VPK sendiri.

## Status sambungan Studio (15 November 2026)

- [x] C ABI versi 1 ditambah sebagai kontrak stabil untuk Engine ↔ Studio.
- [x] Validator addon boleh dipanggil melalui API native dan memberi laporan JSON.
- [x] ZIP builder boleh dipanggil melalui API native dan menolak addon yang gagal validasi.
- [x] Shared library disediakan untuk sasaran Android/GDExtension.
- [ ] Bina dan uji shared library ARM64 menggunakan Android NDK.
- [ ] Tambah adapter GDExtension atau Android JNI di repo Studio.

## Fasa v0.3 - kerja seterusnya

- Import GLB/glTF dalam Engine dan pemeriksaan mesh/skeleton tanpa bergantung pada UI.
- Tambah ujian fail model sebenar serta fail rosak/truncated.
- Cross-build ARM64 Android dan jalankan ujian pada peranti sasaran.
- Pastikan API C ABI dikekalkan serasi; naikkan API version hanya untuk perubahan yang memecahkan kontrak.
