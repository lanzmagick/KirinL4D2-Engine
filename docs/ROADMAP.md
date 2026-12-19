# Roadmap KirinL4D2-Engine

1. v0.1 - asas engine: C++17, CMake, ZIP archive, tests dan profil survivor.
2. v0.2 - pemeriksaan addon: addoninfo, asset path, material references dan validation.
3. v0.3 - model import: glTF/GLB, muatan binari, mesh, skin dan accessor checks.
4. v0.4 - rig matching: retarget skeleton dengan template survivor dan test pose.
5. v0.5 - Source pipeline: SMD/QC export, material prep dan integrasi studiomdl.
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

## Status v0.3.2 - Source reference export
- [x] Export reference SMD untuk triangle list, strip dan fan.
- [x] Export node/skeleton pada reference pose time 0 dan parent hierarchy.
- [x] Penukaran paksi Y-up glTF ke Z-up SMD.
- [x] Transform mesh skinned menggunakan joint world matrix dan inverse bind.
- [x] Export normals, UV0, material name dan weight links.
- [x] Starter QC dengan modelname, body, surfaceprop, cdmaterials dan idle sequence.
- [x] C API, CLI dan ujian output SMD/QC.
- [ ] Uji SMD menggunakan Source studiomdl sebenar.
- [ ] Uji model sebenar daripada workflow Studio.
- [ ] Tambah morph target/VTA, animasi dan multi-skin support.

## Fasa seterusnya - masih dalam Engine
1. Tambah parser/validator SMD untuk round-trip regression checks.
2. Bina template rig survivor yang dibekalkan secara sah dan mapping bone.
3. Retarget mesh dan weights kepada skeleton target serta tambah test pose.
4. Tambah material manifest dan laluan VTF/VMT.
5. Integrasikan compiler Source melalui toolchain luaran yang sah.
6. Hanya selepas semua pipeline Engine diuji, mula adapter Studio.

## Keselamatan dan had
External buffer hanya dibaca dari folder model; tiada URL/network request.
Saiz payload dan output dihadkan. Symlink dan laluan keluar folder ditolak.
Eksport menolak multi-skin, morph targets dan bone scale/shear supaya transform
tidak hilang secara senyap. Round-trip dan studiomdl masih diperlukan sebelum
hasil dianggap playable.

 
## Status v0.3.4 - SMD structural validation
- [x] SMD v1 parser for node, skeleton, triangle and vertex records.
- [x] Validate parent IDs and reject cyclic bone hierarchies.
- [x] Validate finite transforms, vertex attributes, bone links and normalized weights.
- [x] Enforce file, line, bone, influence and triangle limits.
- [x] Exporter validates temporary SMD before installing SMD/QC.
- [x] Expose validation through CLI and C API.
- [x] Regression tests for generated SMD, invalid parent and forward-parent hierarchy.
- [ ] Validate generated output through the actual L4D2 Source model compiler.

## Current Engine-only work
1. Add reviewed target-survivor rig inputs and explicit retarget mapping.
2. Add source texture conversion and VMT generation using user-supplied tools.
3. Test with actual L4D2 compiler and game assets.
4. Validate compiled model in game before creating Studio integration.


## Status v0.4.0 - generic SMD rig retarget
- [x] Read source and target SMD reference skeletons, including skeleton-only target rigs.
- [x] Explicit source-to-target bone-name mapping with complete mapping validation.
- [x] Transform source vertices and normals into target rig reference pose.
- [x] Merge and renormalize weights when bones map to the same target bone.
- [x] Validate the generated SMD and emit a matching starter QC.
- [x] Expose retarget through CLI and C API with identity/offset regression tests.
- [ ] Validate against a real L4D2 survivor reference rig with a reviewed bone map.
- [ ] Verify retargeted model using the actual target L4D2 Source compiler and in-game loader.


## Status v0.4.1 - retarget staging and weight merge hardening
- [x] Cleanup staged SMD/QC files on every return path.
- [x] Canonicalize output directory before comparing against input paths.
- [x] Reject staging-path collisions with source, target rig and mapping input.
- [x] Regression for many-to-one bone mapping and merged normalized weights.
- [x] Regression for no leftover temporary files after successful retarget.
- [ ] Validate retargeted model against a real L4D2 survivor rig and in-game.


## Status v0.5.0 - source material manifest
- [x] Export materials.json beside SMD and QC.
- [x] Record metallic-roughness PBR factors, base colour, emissive, alpha and sidedness.
- [x] Record base-colour, metallic-roughness, normal, occlusion and emissive texture views.
- [x] Record sampler and texture-coordinate transform metadata.
- [x] Store embedded image metadata without duplicating base64 content.
- [x] Validate external image URI as a relative local path, rejecting traversal, URL and symlink paths.
- [x] Mark safe-but-missing image references instead of downloading them.
- [x] Parse manifest JSON and check PBR/texture fields in CI.
- [ ] Convert source images to VTF using a user-provided compatible texture compiler.
- [ ] Generate and validate matching VMT files and test them in L4D2.


## Status v0.6.0 - external Source compiler integration
- [x] Windows/Linux process launcher for a user-supplied studiomdl executable.
- [x] Direct argument passing without shell command expansion.
- [x] Validate QC model path and keep generated outputs below game/models.
- [x] Capture compiler stdout/stderr, propagate exit code and enforce timeout.
- [x] Verify non-empty MDL, VVD and at least one supported VTX companion.
- [x] Fake compiler tests for success, failure, timeout and missing outputs.
- [x] Expose compiler invocation through C API and CLI.
- [x] Add Windows CI build/test job.
- [ ] Run with a real L4D2 studiomdl and real model source files.
- [ ] Load compiled model in L4D2 and verify material, skeleton and playability.


## Status v0.7.0 - Source VMT template generation
- [x] Generate one VMT per glTF material with unique path-safe material names.
- [x] Emit VertexLitGeneric or UnlitGeneric template.
- [x] Add base texture and normal-map references only for safe local images.
- [x] Map glTF MASK/BLEND alpha and double-sided flags to Source material flags.
- [x] Preserve glTF PBR values as metadata; do not claim 1:1 metallic-roughness conversion.
- [x] Stage and transactionally replace the generated materials directory.
- [x] Test VMT content and file layout in Linux/Windows CI.
- [ ] Convert source/embedded images to VTF with a compatible user-provided tool.
- [ ] Validate VMT/VTF through real L4D2 material loading.
