#pragma once
namespace kirin {
inline constexpr int kEngineApiVersion = 1;
inline constexpr const char* kEngineVersion = "0.7.0";
enum class PipelineStage {
    ImportModel, InspectMesh, InspectSkeleton, DetectBody, MapSkeleton,
    SkinMesh, PrepareMaterials, ExportSource, CompileSourceModel, PackageZip
};
const char* engine_version() noexcept;
}
