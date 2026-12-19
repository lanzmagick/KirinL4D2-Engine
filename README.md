# KirinL4D2-Engine

Enjin native C++ untuk KirinL4D2-Studio (Android). Matlamatnya ialah menyediakan
pipeline model karakter Left 4 Dead 2 secara offline dan menghasilkan ZIP untuk
alat ZIP→VPK milik pengguna.

## Status v0.4.1 - Source export and SMD validation

Sudah tersedia:
- C++17 / CMake static library dan shared library libkirin_l4d2_engine.so.
- C ABI versi 1, validator addon dan ZIP32 builder.
- Parser glTF 2.0 / GLB 2.0 dengan buffer BIN, data URI base64 dan external buffer
  lokal dalam folder model.
- Semakan POSITION, NORMAL, TEXCOORD_0, JOINTS/WEIGHTS, index dan bounds.
- Eksport reference SMD, starter QC dan materials.json melalui C API dan CLI.
- Manifest material merekod faktor PBR, alpha, sidedness, sampler, texture transform dan URI imej lokal yang selamat.
- SMD validator v1: semak node hierarchy, reference pose, triangle, nilai finite dan weight links.
- Exporter menjalankan structural self-check ke atas SMD sementara sebelum memasang output.
- Penukaran paksi glTF Y-up ke SMD Z-up, hierarchy bone, inverse-bind skinning,
  normals, UV0, material labels dan vertex influence weights.
- Had 128 joints, 8 influence per vertex dan satu juta triangle untuk eksport.

Had eksport: satu skin, tiada morph target, animasi, retarget skeleton survivor
atau VTF/VMT. Bone dengan scale/shear tidak disokong kerana SMD skeleton record
tidak menyimpan scale. QC ialah starter file sahaja; model masih perlu diperiksa
dan dikompilasi dengan studiomdl. Fail SMD/QC tidak bermaksud model playable.

## Build dan test desktop

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

## CLI

    ./build/kirin_validate /path/to/prepared-addon
    ./build/kirin_zip /path/to/prepared-addon /path/to/addon.zip
    ./build/kirin_model_inspect /path/to/model.glb
    ./build/kirin_model_export /path/to/model.glb ./export my_character
    ./build/kirin_validate_smd ./export/my_character.smd

Eksport menghasilkan my_character.smd, my_character.qc, materials.json dan
materials/models/kirin/*.vmt. VMT template merujuk nama VTF yang dijangka;
imej asal belum ditukar kepada VTF secara automatik.

## Pembahagian repo

Engine: parser, pemeriksaan geometri, SMD/QC export, rig matching dan pipeline Source.
Studio: UI Godot, file picker, import/preview 3D dan adapter GDExtension/JNI.

Studio belum disentuh. VPK kekal di luar skop. Kod/data proprietari Valve tidak
perlu dimasukkan ke repo. Lihat docs/ROADMAP.md dan docs/STUDIO_INTEGRATION.md.


## SMD rig retargeting

Create a target reference SMD containing the target rig's nodes and skeleton
sections. Its triangles section may be empty. Create a UTF-8 mapping file with
one exact source-to-target bone-name pair per line:

    source_bone_name=target_bone_name

Then run:

    ./build/kirin_retarget_smd source.smd target_rig.smd bone-map.txt ./retargeted character

Every source bone must be mapped, target names must be unique, and the output SMD
is validated again. Multiple source bones can map to one target bone; weights
are merged and renormalized. The Engine does not include Valve survivor assets or
assume a built-in bone map. A real L4D2 reference rig and in-game tests are still
required before calling a result playable.

Retarget regression also checks that staged files are cleaned and that many-to-one mappings merge weights correctly.


## External Source compiler

The Engine can invoke a user-supplied studiomdl executable:

    ./build/kirin_studiomdl /path/to/studiomdl /path/to/left4dead2 \
      ./export/my_character.qc ./logs/my_character.log

The command passes -game, the game directory and the QC file directly to the
process API; it does not invoke a command shell. The QC model path must remain
below models/ inside the game directory. The launcher captures stdout/stderr,
enforces a bounded timeout and only reports success when non-empty MDL, VVD
and one VTX companion are present. CI uses a fake compiler; a real L4D2 compiler
and in-game validation are still required.


The exporter also creates Source VMT templates under
materials/models/kirin/. VMT entries only point to expected VTF names when a
safe local source image exists. The Engine does not yet convert PNG/JPEG or
embedded images to VTF; use a compatible external tool and validate the result
with the real L4D2 material system.
