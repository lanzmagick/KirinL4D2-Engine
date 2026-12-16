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
    KIRIN_STATUS_OK = 0, KIRIN_STATUS_INVALID_ARGUMENT = 1,
    KIRIN_STATUS_BUFFER_TOO_SMALL = 2, KIRIN_STATUS_VALIDATION_FAILED = 3,
    KIRIN_STATUS_IO_ERROR = 4, KIRIN_STATUS_INTERNAL_ERROR = 5
} kirin_status;
KIRIN_API int kirin_api_version(void);
KIRIN_API const char* kirin_engine_version(void);
/* Query with output=NULL/cap=0; required_capacity includes the trailing NUL. */
KIRIN_API kirin_status kirin_validate_addon_json(const char*,char*,size_t,size_t*,char*,size_t);
/* Metadata-only glTF 2.0 / GLB 2.0 inspection; binary buffers are not decoded. */
KIRIN_API kirin_status kirin_inspect_model_json(const char*,char*,size_t,size_t*,char*,size_t);
KIRIN_API kirin_status kirin_build_addon_zip(const char*,const char*,char*,size_t);
#ifdef __cplusplus
}
#endif
