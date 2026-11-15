cmake_minimum_required(VERSION 3.16)
project(KirinL4D2Engine VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(KIRIN_ENGINE_SOURCES
    src/engine.cpp
    src/zip.cpp
    src/addon_validator.cpp
    src/c_api.cpp
)

add_library(kirin_l4d2_engine STATIC ${KIRIN_ENGINE_SOURCES})
target_include_directories(kirin_l4d2_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(kirin_l4d2_engine PUBLIC cxx_std_17)
target_compile_definitions(kirin_l4d2_engine PUBLIC KIRIN_ENGINE_STATIC)
set_target_properties(kirin_l4d2_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(KIRIN_BUILD_SHARED "Build the shared library used by Studio / Android" ON)
option(KIRIN_BUILD_CLI "Build ZIP and validator command line tools" ON)
option(KIRIN_BUILD_TESTS "Build unit tests" ON)

if(KIRIN_BUILD_SHARED)
    add_library(kirin_l4d2_engine_shared SHARED ${KIRIN_ENGINE_SOURCES})
    target_include_directories(kirin_l4d2_engine_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_features(kirin_l4d2_engine_shared PUBLIC cxx_std_17)
    target_compile_definitions(kirin_l4d2_engine_shared PRIVATE KIRIN_ENGINE_BUILD)
    set_target_properties(kirin_l4d2_engine_shared PROPERTIES
        OUTPUT_NAME kirin_l4d2_engine
        ARCHIVE_OUTPUT_NAME kirin_l4d2_engine_shared
    )
endif()

if(KIRIN_BUILD_CLI)
    add_executable(kirin_zip tools/kirin_zip.cpp)
    target_link_libraries(kirin_zip PRIVATE kirin_l4d2_engine)
    add_executable(kirin_validate tools/kirin_validate.cpp)
    target_link_libraries(kirin_validate PRIVATE kirin_l4d2_engine)
endif()

if(KIRIN_BUILD_TESTS)
    enable_testing()
    add_executable(test_zip tests/test_zip.cpp)
    target_link_libraries(test_zip PRIVATE kirin_l4d2_engine)
    add_test(NAME zip_core COMMAND test_zip)
    add_executable(test_validator tests/test_validator.cpp)
    target_link_libraries(test_validator PRIVATE kirin_l4d2_engine)
    add_test(NAME addon_validator COMMAND test_validator)
    if(KIRIN_BUILD_SHARED)
        add_executable(test_c_api tests/test_c_api.cpp)
        target_link_libraries(test_c_api PRIVATE kirin_l4d2_engine_shared)
        add_test(NAME c_api_shared_library COMMAND test_c_api)
    endif()
endif()
