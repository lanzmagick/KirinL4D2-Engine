# Studio / Android integration contract

KirinL4D2-Engine is the native backend for KirinL4D2-Studio. Studio should call the
Engine through the versioned C ABI in include/kirin/c_api.h.

## Current native API

- kirin_api_version() returns the C ABI version.
- kirin_engine_version() returns the Engine release version.
- kirin_inspect_model_json() parses glTF 2.0 / GLB 2.0 metadata and returns counts
  for meshes, primitives, vertices, triangles, nodes, scenes, skins, joints,
  materials and animations.
- kirin_validate_addon_json() returns the addon validation JSON.
- kirin_build_addon_zip() validates the addon and packages it as ZIP.

For JSON report functions, call once with output=NULL and output_capacity=0.
required_capacity includes the trailing NUL byte. Allocate that size and call
again. KIRIN_STATUS_VALIDATION_FAILED means a complete report was returned but
the input did not pass validation.

All exported functions use C-compatible types and C++ exceptions do not cross
the C ABI boundary.

## Android ARM64 shared library

    cmake -S . -B build-android-arm64 \
      -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
      -DANDROID_ABI=arm64-v8a \
      -DANDROID_PLATFORM=android-24 \
      -DKIRIN_BUILD_SHARED=ON \
      -DKIRIN_BUILD_CLI=OFF \
      -DKIRIN_BUILD_TESTS=OFF
    cmake --build build-android-arm64 --config Release

Output is libkirin_l4d2_engine.so. Package it through the native-library
mechanism used by the Studio app.

## Godot adapter boundary

GDScript cannot call arbitrary C ABI symbols directly. Studio needs a thin
GDExtension or Android plugin/JNI adapter that loads the library, checks the API
version, converts JSON reports to Godot data and forwards status to the UI.
Keep this adapter in the Studio repository.

## Current limitations

Model inspection is metadata-only: external/data buffers are not loaded, vertex
payloads are not decoded, and GLB/glTF is not converted into Source models.
Model import, retargeting, material conversion and MDL/VVD/VTX compilation
remain roadmap work.
