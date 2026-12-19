cmake_minimum_required(VERSION 3.16)
project(KirinL4D2Engine VERSION 0.6.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(KIRIN_BUILD_SHARED "Build the shared library used by Studio / Android" ON)
option(KIRIN_BUILD_CLI "Build ZIP, validator, inspector and exporter tools" ON)
option(KIRIN_BUILD_TESTS "Build unit tests" ON)

add_library(kirin_l4d2_engine STATIC
    src/engine.cpp
    src/zip.cpp
    src/addon_validator.cpp
    src/model_inspector.cpp
    src/model_exporter.cpp
    src/smd_validator.cpp src/smd_retargeter.cpp src/source_compiler.cpp
    src/cgltf_impl.cpp
    src/c_api.cpp
)
target_include_directories(kirin_l4d2_engine PUBLIC include PRIVATE third_party/cgltf)
target_compile_features(kirin_l4d2_engine PUBLIC cxx_std_17)
target_compile_definitions(kirin_l4d2_engine PUBLIC KIRIN_ENGINE_STATIC)
set_target_properties(kirin_l4d2_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(KIRIN_BUILD_SHARED)
    add_library(kirin_l4d2_engine_shared SHARED
        src/engine.cpp src/zip.cpp src/addon_validator.cpp
        src/model_inspector.cpp src/model_exporter.cpp
        src/smd_validator.cpp src/smd_retargeter.cpp src/source_compiler.cpp src/cgltf_impl.cpp src/c_api.cpp)
    target_include_directories(kirin_l4d2_engine_shared PUBLIC include PRIVATE third_party/cgltf)
    target_compile_features(kirin_l4d2_engine_shared PUBLIC cxx_std_17)
    target_compile_definitions(kirin_l4d2_engine_shared PRIVATE KIRIN_ENGINE_BUILD)
    set_target_properties(kirin_l4d2_engine_shared PROPERTIES
        OUTPUT_NAME kirin_l4d2_engine ARCHIVE_OUTPUT_NAME kirin_l4d2_engine_shared)
endif()

if(KIRIN_BUILD_CLI)
    add_executable(kirin_zip tools/kirin_zip.cpp)
    target_link_libraries(kirin_zip PRIVATE kirin_l4d2_engine)
    add_executable(kirin_validate tools/kirin_validate.cpp)
    target_link_libraries(kirin_validate PRIVATE kirin_l4d2_engine)
    add_executable(kirin_model_inspect tools/kirin_model_inspect.cpp)
    target_link_libraries(kirin_model_inspect PRIVATE kirin_l4d2_engine)
    add_executable(kirin_model_export tools/kirin_model_export.cpp)
    target_link_libraries(kirin_model_export PRIVATE kirin_l4d2_engine)
    add_executable(kirin_validate_smd tools/kirin_validate_smd.cpp)
    target_link_libraries(kirin_validate_smd PRIVATE kirin_l4d2_engine)
    add_executable(kirin_retarget_smd tools/kirin_retarget_smd.cpp)
    target_link_libraries(kirin_retarget_smd PRIVATE kirin_l4d2_engine)
    add_executable(kirin_studiomdl tools/kirin_studiomdl.cpp)
    target_link_libraries(kirin_studiomdl PRIVATE kirin_l4d2_engine)
endif()

if(KIRIN_BUILD_TESTS)
    enable_testing()
    add_executable(test_zip tests/test_zip.cpp)
    target_link_libraries(test_zip PRIVATE kirin_l4d2_engine)
    add_test(NAME zip_core COMMAND test_zip)
    add_executable(test_validator tests/test_validator.cpp)
    target_link_libraries(test_validator PRIVATE kirin_l4d2_engine)
    add_test(NAME addon_validator COMMAND test_validator)
    add_executable(test_model_inspector tests/test_model_inspector.cpp)
    target_link_libraries(test_model_inspector PRIVATE kirin_l4d2_engine)
    add_test(NAME model_inspector COMMAND test_model_inspector)

    add_executable(test_smd_retargeter tests/test_smd_retargeter.cpp)
    target_link_libraries(test_smd_retargeter PRIVATE kirin_l4d2_engine)
    add_test(NAME smd_retargeter COMMAND test_smd_retargeter)

    add_executable(fake_studiomdl tests/fake_studiomdl.cpp)
    add_executable(test_source_compiler tests/test_source_compiler.cpp)
    target_link_libraries(test_source_compiler PRIVATE kirin_l4d2_engine)
    target_compile_definitions(test_source_compiler PRIVATE
        KIRIN_FAKE_STUDIOMDL="$<TARGET_FILE:fake_studiomdl>")
    add_dependencies(test_source_compiler fake_studiomdl)
    add_test(NAME source_compiler_launcher COMMAND test_source_compiler)


    if(KIRIN_BUILD_SHARED)
        add_executable(test_c_api tests/test_c_api.cpp)
        target_link_libraries(test_c_api PRIVATE kirin_l4d2_engine_shared)
        add_test(NAME c_api_shared_library COMMAND test_c_api)
    endif()
endif()
