# Studio / Android integration contract

KirinL4D2-Engine is the native backend for KirinL4D2-Studio. Studio should call the
Engine through the versioned C ABI in `include/kirin/c_api.h`; it should not
reimplement addon validation or ZIP packaging in GDScript.

## Current native API

- `kirin_api_version()` returns the C ABI version. Studio adapters must check it
  before calling other functions.
- `kirin_engine_version()` returns the Engine release version string.
- `kirin_validate_addon_json()` returns a JSON report containing `valid`,
  `model_count`, `material_count`, `error_count`, and an `issues` array. The
  `required_capacity` output includes the trailing NUL byte. Call first with a
  null output buffer and zero capacity to obtain the required size, allocate the
  buffer, then call again. `KIRIN_STATUS_VALIDATION_FAILED` means a complete
  report was returned but the addon contains structural errors.
- `kirin_build_addon_zip()` validates the addon and only creates a ZIP when the
  structural report has no errors. The ZIP destination must be outside the addon
  directory. VPK creation remains outside this project's scope.

All exported functions use C-compatible types and return status codes. C++
exceptions are caught inside the boundary and never cross into the Studio host.

## Build the Android ARM64 shared library

Install Android NDK and CMake, then run from the Engine repository root:

```sh
cmake -S . -B build-android-arm64 \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-24 \
  -DKIRIN_BUILD_SHARED=ON \
  -DKIRIN_BUILD_CLI=OFF \
  -DKIRIN_BUILD_TESTS=OFF
cmake --build build-android-arm64 --config Release
```

The shared library output is `libkirin_l4d2_engine.so` (under the CMake build
configuration directory where applicable). Package it through the Android
native-library mechanism used by the Studio app.

## Godot adapter boundary

GDScript cannot call arbitrary C ABI symbols directly. Studio needs a thin
GDExtension or Android plugin/JNI adapter that loads this shared library, checks
`kirin_api_version()`, converts the JSON report into Godot data, and forwards
validation/package status to the UI. Keep that adapter in the Studio repository;
keep model conversion, addon validation and ZIP work in Engine.

## Current limitations

This API exposes the existing structural validator and ZIP builder. It does not
turn raw GLB/glTF/FBX/OBJ assets into Source engine models. Model import,
retargeting, material conversion and MDL/VVD/VTX compilation remain roadmap work.
