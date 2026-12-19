#pragma once

#include "../impl_core.hpp"

#include <hatsune/utils/pipeline_manager.hpp>

#undef Bool

#include <slang.h>
#include <slang-com-ptr.h>

#include <unordered_map>
#include <optional>

namespace hatsune
{
    struct ImplDevice;

    using ShaderFileTimeSet = std::map<std::filesystem::path, std::chrono::file_clock::time_point>;

    struct StageLayout
    {
        std::string push_layout;
        std::array<u32, 3> thread_group_size = {}; // Zero for non-compute stages.
        auto operator==(StageLayout const &) const -> bool = default;
    };

    struct StageMetadata
    {
        ShaderFileTimeSet dependencies;
        StageLayout layout;
    };

    struct VirtualFileState
    {
        std::string contents;
        std::chrono::file_clock::time_point timestamp;
    };

    using VirtualFileSet = std::map<std::string, VirtualFileState>;

    struct ImplPipelineManager final : ImplHandle
    {
        enum class ShaderStage
        {
            COMP,
            VERT,
            FRAG,
            TESS_CONTROL,
            TESS_EVAL,
            TASK,
            MESH,
            RAY_GEN,
            RAY_INTERSECT,
            RAY_ANY_HIT,
            RAY_CLOSEST_HIT,
            RAY_MISS,
            RAY_CALLABLE,
        };

        PipelineManagerInfo info = {};

        static thread_local bool tl_last_spirv_from_cache;

        VirtualFileSet virtual_files = {};

        // Set for the duration of compile_pipelines_parallel / reload_all_parallel.
        // Allows create_raster/rt_pipeline to fan out their per-stage get_spirv calls
        // and to share the outer ParallelState's print mutex for interleave-free output.
        PipelineManagerParallelInfo const * current_parallel_info = nullptr;
        std::mutex * current_print_mtx = nullptr;
        std::atomic<u32> * current_completed_stages = nullptr;
        std::atomic<u32> * current_stage_cache_hits = nullptr;
        u32 current_total_stages = 0;

        template <typename PipeT, typename InfoT>
        struct PipelineState
        {
            std::shared_ptr<PipeT> pipeline_ptr = {};
            InfoT info = {};
            std::chrono::file_clock::time_point last_hotload_time = {};
            ShaderFileTimeSet observed_hotload_files = {};
            std::vector<StageLayout> stage_layouts = {};

            void add_stage(StageMetadata & stage)
            {
                observed_hotload_files.merge(stage.dependencies);
                stage_layouts.push_back(std::move(stage.layout));
            }
        };

        using ComputePipelineState = PipelineState<ComputePipeline, ComputePipelineCompileInfo>;
        using RasterPipelineState = PipelineState<RasterPipeline, RasterPipelineCompileInfo>;
        using RayTracingPipelineState = PipelineState<RayTracingPipeline, RayTracingPipelineCompileInfo>;

        std::vector<ComputePipelineState> compute_pipelines;
        std::vector<RasterPipelineState> raster_pipelines;
        std::vector<RayTracingPipelineState> ray_tracing_pipelines;

        ImplPipelineManager(PipelineManagerInfo && a_info);

        auto create_ray_tracing_pipeline(RayTracingPipelineCompileInfo const & a_info) -> Result<RayTracingPipelineState>;
        auto create_compute_pipeline(ComputePipelineCompileInfo const & a_info) -> Result<ComputePipelineState>;
        auto create_raster_pipeline(RasterPipelineCompileInfo const & a_info) -> Result<RasterPipelineState>;
        void remove_ray_tracing_pipeline(std::shared_ptr<RayTracingPipeline> const & pipeline);
        void remove_compute_pipeline(std::shared_ptr<ComputePipeline> const & pipeline);
        void remove_raster_pipeline(std::shared_ptr<RasterPipeline> const & pipeline);
        void add_virtual_file(VirtualFileInfo const & virtual_info);
        auto reload_all() -> PipelineReloadResult;
        auto all_pipelines_valid() const -> bool;

        auto try_load_shader_cache(std::filesystem::path const & cache_folder, uint64_t shader_info_hash, StageMetadata & metadata) -> Result<std::vector<u32>>;
        void save_shader_cache(std::filesystem::path const & out_folder, uint64_t shader_info_hash, std::vector<u32> const & spirv, StageMetadata const & metadata);
        auto full_path_to_file(std::filesystem::path const & path) -> Result<std::filesystem::path>;

        auto hash_shader_info(std::string const & source_string, ShaderCompileInfo const & compile_options, ImplPipelineManager::ShaderStage shader_stage, u32 push_data_size) -> uint64_t;
        auto get_spirv(ShaderCompileInfo const & shader_info, std::string const & debug_name_opt, ShaderStage shader_stage, u32 push_data_size,
                       StageMetadata & metadata, std::optional<std::array<u32, 3>> expected_group = {}) -> Result<std::vector<u32>>;
        auto get_spirv_slang(ShaderCompileInfo const & shader_info, ShaderStage shader_stage, u32 push_data_size, ShaderCode const & code, StageMetadata & metadata) -> Result<std::vector<u32>>;

        static auto zero_ref_callback(ImplHandle const * handle);
    };
} // namespace hatsune
