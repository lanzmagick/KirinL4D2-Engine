#pragma once

namespace kirin {
inline constexpr int kEngineApiVersion = 1;
inline constexpr const char* kEngineVersion = "0.1.0";

// Pipeline stages below describe planned capabilities, not finished features.
enum class PipelineStage {
    ImportModel,
    DetectBody,
    MapSkeleton,
    SkinMesh,
    PrepareMaterials,
    CompileSourceModel,
    PackageZip
};

const char* engine_version() noexcept;
}
