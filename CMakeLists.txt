cmake_minimum_required(VERSION 3.16)
project(KirinL4D2Engine VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(kirin_l4d2_engine STATIC
    src/engine.cpp
    src/zip.cpp
    src/addon_validator.cpp
)
target_include_directories(kirin_l4d2_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(kirin_l4d2_engine PUBLIC cxx_std_17)

option(KIRIN_BUILD_CLI "Build ZIP command line tool" ON)
option(KIRIN_BUILD_TESTS "Build unit tests" ON)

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
endif()
