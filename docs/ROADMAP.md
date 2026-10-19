# Roadmap (cadangan, bukan status siap)

1. **v0.1 - asas engine**: C++17, CMake, command line ZIP archive, tests, profil survivor. Tiada compiler L4D2 lagi.
2. **v0.2 - pemeriksaan aset**: addoninfo, asset path, material references, laporan validation sebelum export.
3. **v0.3 - import model**: GLB/glTF, mesh inspection, skeleton inspection, ARM64 Android cross-build.
4. **v0.4 - rig matching**: retarget skeleton dengan template survivor dan test pose, bukan janji keserasian automatik 100%.
5. **v0.5 - pipeline Source model**: penjana QC/SMD/material, proof-of-concept compile MDL/VVD/VTX. Semak lesen/alatan pihak ketiga dan uji Android.
6. **v0.6 - Studio integration**: C++ GDExtension / Android bridge, progress, errors, output ZIP.
7. **v1.0 - playable validation**: uji first-person arms, material, animasi dan load sebenar dalam L4D2.

**Nota:** ZIP builder bukan compiler Source. VPK sengaja di luar skop kerana pengguna mempunyai alat ZIP→VPK sendiri.


## Kemas kini v0.2

- Validator struktur `addoninfo.txt`, model companions, collision dan symlink telah ditambah.
- CLI `kirin_validate` memberi kod keluar bukan sifar untuk ralat.
- Seterusnya: semakan metadata/material sebenar dan penghubung Android.
