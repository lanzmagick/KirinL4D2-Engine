# Studio / Android integration contract

KirinL4D2-Engine is the native backend for KirinL4D2-Studio. Studio calls the
Engine through the versioned C ABI in include/kirin/c_api.h.

## Current native API

- kirin_api_version() returns the C ABI version.
- kirin_engine_version() returns the Engine release version.
- kirin_inspect_model_json() validates glTF/GLB local buffers, geometry, indices,
  skinning references and bounds.
- kirin_export_model_source() writes reference SMD, starter QC, materials.json and Source VMT templates.
- kirin_validate_addon_json() returns the addon validation JSON.
- kirin_build_addon_zip() validates an addon and packages it as ZIP.

The model exporter receives the glTF/GLB path, output directory and lowercase
model stem. It creates a matching SMD and QC. It does not compile MDL/VVD/VTX
or convert source images to VTF. It emits VMT templates only. The SMD/QC still require studiomdl and in-game validation.

For JSON report functions, call with output=NULL and capacity=0 first.
required_capacity includes the trailing NUL byte. Allocate that size and call
again. KIRIN_STATUS_VALIDATION_FAILED means a full report was returned but the
input did not pass validation.

C++ exceptions never cross the C ABI boundary.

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

Engine can inspect geometry, export one-skin reference SMD/QC and validate SMD v1 structure. It has not yet
retargeted against a real survivor rig, generated VTF/VMT, invoked a real
Source model compiler build or validated playability. Studio integration remains on hold until those Engine
steps are completed.


The material manifest does not convert images to VTF or produce final VMT files.
Those remain on the Engine roadmap and must be tested with compatible tools.


The native API includes kirin_compile_source_model() for a user-supplied
studiomdl executable, game directory, QC file and compile log path. It does not
invoke a shell, captures process output and checks compiled MDL/VVD/VTX files.
Fake compiler tests validate process orchestration only, not compatibility with
the real L4D2 compiler.


VMT templates retain glTF PBR properties as metadata; Source's VertexLitGeneric
is not treated as a direct metallic-roughness equivalent. VTF conversion and
visual validation with the real L4D2 material system remain pending.
