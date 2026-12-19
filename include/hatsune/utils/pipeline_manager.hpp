#pragma once

#include <hatsune/device.hpp>

#include <filesystem>
#include <functional>

namespace hatsune
{
    struct ShaderFile
    {
        std::filesystem::path path;
    };

    // In-memory Slang source.
    struct ShaderCode
    {
        std::string string;
    };

    using ShaderSource = std::variant<std::monostate, ShaderFile, ShaderCode>;

    struct ShaderDefine
    {
        std::string name = {};
        std::string value = {};
    };

    struct ShaderCompileInfo
    {
        ShaderSource source = std::monostate{};
        std::optional<std::string> entry_point = {};
        std::vector<ShaderDefine> defines = {};
        std::optional<bool> enable_debug_info = {};
        std::optional<ShaderCreateFlags> create_flags = {};
        std::optional<u32> required_subgroup_size = {};
        // Generated shader::push_layout. An empty string explicitly requires no push block.
        std::optional<std::string> expected_push_layout = {};
    };

    struct RayTracingPipelineCompileInfo
    {
        std::vector<ShaderCompileInfo> ray_gen_infos = {};
        std::vector<ShaderCompileInfo> intersection_infos = {};
        std::vector<ShaderCompileInfo> any_hit_infos = {};
        std::vector<ShaderCompileInfo> callable_infos = {};
        std::vector<ShaderCompileInfo> closest_hit_infos = {};
        std::vector<ShaderCompileInfo> miss_hit_infos = {};
        std::vector<RayTracingShaderGroupInfo> shader_groups_infos = {};
        u32 max_ray_recursion_depth = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        std::string name = {};
    };

    struct ComputePipelineCompileInfo
    {
        ShaderSource source = std::monostate{};
        std::optional<std::string> entry_point = {};
        std::vector<ShaderDefine> defines = {};
        std::optional<bool> enable_debug_info = {};
        std::optional<ShaderCreateFlags> create_flags = {};
        std::optional<u32> required_subgroup_size = {};
        // Generated shader::push_layout. An empty string explicitly requires no push block.
        std::optional<std::string> expected_push_layout = {};
        // Generated shader::thread_group_size (numthreads), independent of the subgroup size.
        // If omitted, the first valid pipeline still fixes the dimensions for hot reload.
        std::optional<std::array<u32, 3>> expected_thread_group_size = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        std::string name = {};
    };

    struct RasterPipelineCompileInfo
    {
        std::optional<ShaderCompileInfo> mesh_shader_info = {};
        std::optional<ShaderCompileInfo> vertex_shader_info = {};
        std::optional<ShaderCompileInfo> tesselation_control_shader_info = {};
        std::optional<ShaderCompileInfo> tesselation_evaluation_shader_info = {};
        std::optional<ShaderCompileInfo> fragment_shader_info = {};
        std::optional<ShaderCompileInfo> task_shader_info = {};
        std::vector<RenderAttachment> color_attachments = {};
        std::optional<DepthTestInfo> depth_test = {};
        RasterizerInfo raster = {};
        TesselationInfo tesselation = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        std::string name = {};
    };

    struct PipelineManagerInfo
    {
        Device device;
        // Search in order. Include HATSUNE_SHADER_INCLUDE_DIR (from hatsune::shader_manager)
        // or your deployed shader headers when using <hatsune/hatsune.slang>.
        std::vector<std::filesystem::path> root_paths = {};
        std::optional<std::filesystem::path> write_out_spirv = {};
        std::optional<std::filesystem::path> spirv_cache_folder = {};
        bool register_null_pipelines_when_first_compile_fails = false;
        // Applied to virtual files; Slang reads physical files directly.
        std::function<void(std::string &, std::filesystem::path const & path)> custom_preprocessor = {};
        std::optional<std::string> default_entry_point = {};
        std::vector<ShaderDefine> default_defines = {};
        std::optional<bool> default_enable_debug_info = {};
        std::optional<ShaderCreateFlags> default_create_flags = {};
        std::optional<u32> default_required_subgroup_size = {};
        std::string name = {};
    };

    struct VirtualFileInfo
    {
        std::string name = {};
        std::string contents = {};
    };

    // Generic parallel executor interface for pipeline compilation.
    // hatsune does not depend on any specific thread pool implementation.
    // user_data: arbitrary pointer forwarded to blocking_parallel_for (e.g. a ThreadPool*).
    // blocking_parallel_for: must call task_fn(task_user_data, i, thread_index) for every i in [0, count),
    //   optionally from multiple threads, and MUST block until all invocations complete.
    //   thread_index identifies which worker executed the task (implementation-defined, e.g. 0..N-1).
    // worker_thread_count: total number of worker threads (used for "x/y active" display).
    // print_fn (optional): called under an internal mutex after each pipeline finishes.
    //   msg: null-terminated progress string, e.g. "[ 42%] OK   my_shader".
    //   thread_index: which worker thread compiled this pipeline.
    //   active_workers: how many workers are still compiling after this one finished.
    //   total_workers: worker_thread_count value passed in.
    struct PipelineManagerParallelInfo
    {
        void * user_data = {};
        void (*blocking_parallel_for)(
            void * user_data,
            u32 count,
            void * task_user_data,
            void (*task_fn)(void * task_user_data, u32 task_index, u32 thread_index)) = {};
        u32 worker_thread_count = 0;
        void * print_user_data = {};
        void (*print_fn)(void * print_user_data, char const * msg, u32 thread_index, u32 active_workers, u32 total_workers) = {};
    };

    // Results returned by compile_pipelines_parallel, in the same order as the input vectors.
    struct PipelineCompileBatch
    {
        std::vector<Result<std::shared_ptr<ComputePipeline>>> compute = {};
        std::vector<Result<std::shared_ptr<RasterPipeline>>> raster = {};
        std::vector<Result<std::shared_ptr<RayTracingPipeline>>> ray_tracing = {};
    };

    struct PipelineReloadSuccess
    {
    };
    struct PipelineReloadError
    {
        std::string message;
    };
    using NoPipelineChanged = std::monostate;

    using PipelineReloadResult = std::variant<NoPipelineChanged, PipelineReloadSuccess, PipelineReloadError>;

    struct ImplPipelineManager;
    extern template struct ManagedPtr<ImplPipelineManager>;
    struct PipelineManager : ManagedPtr<ImplPipelineManager>
    {
        PipelineManager() = default;
        PipelineManager(PipelineManagerInfo info);

        auto add_ray_tracing_pipeline(RayTracingPipelineCompileInfo const & info) -> Result<std::shared_ptr<RayTracingPipeline>>;
        auto add_compute_pipeline(ComputePipelineCompileInfo info) -> Result<std::shared_ptr<ComputePipeline>>;
        auto add_raster_pipeline(RasterPipelineCompileInfo const & info) -> Result<std::shared_ptr<RasterPipeline>>;
        // Compiles all supplied pipelines in parallel using the provided thread pool abstraction.
        // All add_*_pipeline2 calls and compile_pipelines_parallel calls must be externally serialized;
        // only the internal per-pipeline work is parallelised.
        auto compile_pipelines_parallel(
            std::vector<ComputePipelineCompileInfo> computes,
            std::vector<RasterPipelineCompileInfo> rasters,
            std::vector<RayTracingPipelineCompileInfo> ray_tracings,
            PipelineManagerParallelInfo parallel_info) -> PipelineCompileBatch;
        // Like reload_all(), but compiles changed pipelines in parallel. Each compatible
        // replacement is committed even if a different pipeline fails the layout check.
        auto reload_all_parallel(PipelineManagerParallelInfo parallel_info) -> PipelineReloadResult;
        void remove_ray_tracing_pipeline(std::shared_ptr<RayTracingPipeline> const & pipeline);
        void remove_compute_pipeline(std::shared_ptr<ComputePipeline> const & pipeline);
        void remove_raster_pipeline(std::shared_ptr<RasterPipeline> const & pipeline);
        void add_virtual_file(VirtualFileInfo const & info);
        // Preserve the live stages' push-data layouts and compute thread group dimensions.
        // A failed compile or incompatible edit leaves that pipeline (and its SBT) usable.
        auto reload_all() -> PipelineReloadResult;
        auto all_pipelines_valid() const -> bool;
    };
} // namespace hatsune
