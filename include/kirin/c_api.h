#pragma once

#include <stddef.h>

#if defined(_WIN32)
#  if defined(KIRIN_ENGINE_BUILD)
#    define KIRIN_API __declspec(dllexport)
#  elif defined(KIRIN_ENGINE_STATIC)
#    define KIRIN_API
#  else
#    define KIRIN_API __declspec(dllimport)
#  endif
#else
#  define KIRIN_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define KIRIN_ENGINE_API_VERSION 1

typedef enum kirin_status {
    KIRIN_STATUS_OK = 0,
    KIRIN_STATUS_INVALID_ARGUMENT = 1,
    KIRIN_STATUS_BUFFER_TOO_SMALL = 2,
    KIRIN_STATUS_VALIDATION_FAILED = 3,
    KIRIN_STATUS_IO_ERROR = 4,
    KIRIN_STATUS_INTERNAL_ERROR = 5
} kirin_status;

/* Stable C ABI entry points for Godot GDExtension / Android JNI adapters. */
KIRIN_API int kirin_api_version(void);
KIRIN_API const char* kirin_engine_version(void);

/*
 * Writes a JSON validation report into output.
 * required_capacity includes the trailing NUL byte. Call once with output=NULL
 * and output_capacity=0 to query the required capacity; this returns
 * KIRIN_STATUS_BUFFER_TOO_SMALL when a report is available.
 * KIRIN_STATUS_VALIDATION_FAILED means the report was written successfully,
 * but the addon contains one or more structural errors.
 */
KIRIN_API kirin_status kirin_validate_addon_json(
    const char* addon_directory,
    char* output,
    size_t output_capacity,
    size_t* required_capacity,
    char* error,
    size_t error_capacity);

/* Validates an addon and packages it as ZIP. Invalid addons are not packaged. */
KIRIN_API kirin_status kirin_build_addon_zip(
    const char* addon_directory,
    const char* output_zip,
    char* error,
    size_t error_capacity);

#ifdef __cplusplus
} /* extern "C" */
#endif
