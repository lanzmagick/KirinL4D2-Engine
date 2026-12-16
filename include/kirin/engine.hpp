#pragma once
namespace kirin {
inline constexpr int kEngineApiVersion = 1;
inline constexpr const char* kEngineVersion = "0.3.0";
enum class PipelineStage {
    ImportModel, InspectMesh, InspectSkeleton, DetectBody, MapSkeleton,
    SkinMesh, PrepareMaterials, CompileSourceModel, PackageZip
};
const char* engine_version() noexcept;
}
