# Studio / Android integration contract

KirinL4D2-Engine is the native backend for KirinL4D2-Studio. Studio calls the
Engine through the versioned C ABI in include/kirin/c_api.h.

## Current native API

- kirin_api_version() returns the C ABI version.
- kirin_engine_version() returns the Engine release version.
- kirin_inspect_model_json() loads and validates glTF 2.0 / GLB 2.0 local buffers,
  geometry attributes, indices, skinning references and bounds.
- kirin_validate_addon_json() returns the addon validation JSON.
- kirin_build_addon_zip() validates an addon and packages it as ZIP.

For JSON report functions, call once with output=NULL and output_capacity=0.
required_capacity includes the trailing NUL byte. Allocate that size and call
again. KIRIN_STATUS_VALIDATION_FAILED means a complete report was returned but
the input did not pass validation.

All exported functions use C-compatible types; C++ exceptions do not cross the
C ABI boundary.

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

Engine now validates local model payloads and reports geometry/skinning data.
It does not yet export SMD/QC or compile Source MDL/VVD/VTX. Retargeting, material
conversion and playable validation remain Engine roadmap work before Studio.
