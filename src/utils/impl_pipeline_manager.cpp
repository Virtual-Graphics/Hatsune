#include "../impl_core.hpp"
#include "../impl_managed_ptr.hpp"

#include "hatsune/utils/pipeline_manager.hpp"
#include "impl_pipeline_manager.hpp"

#include <tuple>

#include <thread>
#include <utility>
#include <sstream>
#include <iostream>
#include <string>
#include <algorithm>
#include <unordered_map>
#include <atomic>
#include <mutex>
#include <cstdio>

// static auto const PRAGMA_ONCE_REGEX = RE2(R"regex(\s*#\s*pragma\s+once\s*)regex");
static void shader_preprocess(std::string & file_str, std::filesystem::path const & path)
{
    std::string line = {};
    std::stringstream file_ss{file_str};
    std::stringstream result_ss = {};
    bool has_pragma_once = false;
    auto abs_path_str = path.string();
    if (std::filesystem::exists(path))
    {
        abs_path_str = std::filesystem::absolute(path).string();
    }
    auto remove_iter = std::remove_if(
        abs_path_str.begin(), abs_path_str.end(),
        [](char c)
        {
            return !((c >= 'a' && c <= 'z') ||
                     (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') ||
                     c == '_');
        });
    abs_path_str.erase(remove_iter, abs_path_str.end());

    auto check_for_pragma_once = [](std::string const & line)
    {
        auto pragma_pos = line.find("#pragma");
        auto once_pos = line.find("once");
        return pragma_pos != std::string::npos && once_pos != std::string::npos && once_pos > pragma_pos;
        // return RE2::FullMatch(line, PRAGMA_ONCE_REGEX);
    };

    while (std::getline(file_ss, line))
    {
        if (!has_pragma_once && check_for_pragma_once(line))
        {
            result_ss << "#if !defined(" << abs_path_str << ")\n";
            has_pragma_once = true;
        }
        else
        {
            result_ss << line << "\n";
        }
    }
    if (has_pragma_once)
    {
        result_ss << "\n#define " << abs_path_str << "\n#endif\n";
    }
    file_str = result_ss.str();
}

namespace hatsune
{
    thread_local bool ImplPipelineManager::tl_last_spirv_from_cache = false;

    auto to_shader_compile_info(ComputePipelineCompileInfo const & src) -> ShaderCompileInfo
    {
        ShaderCompileInfo ret = {};
        ret.source = src.source;
        ret.entry_point = src.entry_point;
        ret.defines = src.defines;
        ret.enable_debug_info = src.enable_debug_info;
        ret.create_flags = src.create_flags;
        ret.required_subgroup_size = src.required_subgroup_size;
        ret.expected_push_layout = src.expected_push_layout;
        return ret;
    }

} // namespace hatsune

namespace
{
    auto slang_stage(hatsune::ImplPipelineManager::ShaderStage stage) -> SlangStage
    {
        using enum hatsune::ImplPipelineManager::ShaderStage;
        switch (stage)
        {
        case COMP: return SLANG_STAGE_COMPUTE;
        case VERT: return SLANG_STAGE_VERTEX;
        case FRAG: return SLANG_STAGE_FRAGMENT;
        case TESS_CONTROL: return SLANG_STAGE_HULL;
        case TESS_EVAL: return SLANG_STAGE_DOMAIN;
        case TASK: return SLANG_STAGE_AMPLIFICATION;
        case MESH: return SLANG_STAGE_MESH;
        case RAY_GEN: return SLANG_STAGE_RAY_GENERATION;
        case RAY_INTERSECT: return SLANG_STAGE_INTERSECTION;
        case RAY_ANY_HIT: return SLANG_STAGE_ANY_HIT;
        case RAY_CLOSEST_HIT: return SLANG_STAGE_CLOSEST_HIT;
        case RAY_MISS: return SLANG_STAGE_MISS;
        case RAY_CALLABLE: return SLANG_STAGE_CALLABLE;
        }
        return SLANG_STAGE_NONE;
    }

    auto stage_string(hatsune::ImplPipelineManager::ShaderStage stage) -> std::string_view
    {
        switch (stage)
        {
        case hatsune::ImplPipelineManager::ShaderStage::COMP: return "comp";
        case hatsune::ImplPipelineManager::ShaderStage::VERT: return "vert";
        case hatsune::ImplPipelineManager::ShaderStage::FRAG: return "frag";
        case hatsune::ImplPipelineManager::ShaderStage::TESS_CONTROL: return "tess_ctrl";
        case hatsune::ImplPipelineManager::ShaderStage::TESS_EVAL: return "tess_eval";
        case hatsune::ImplPipelineManager::ShaderStage::TASK: return "task";
        case hatsune::ImplPipelineManager::ShaderStage::MESH: return "mesh";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_GEN: return "rgen";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_INTERSECT: return "rint";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_ANY_HIT: return "rahit";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_CLOSEST_HIT: return "rchit";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_MISS: return "rmiss";
        case hatsune::ImplPipelineManager::ShaderStage::RAY_CALLABLE: return "rcall";
        default: return "UNKNOWN";
        }
    }
} // namespace

namespace hatsune
{
    void inherit_shader_compile_options(auto & dst, auto const & src)
    {
        if (!dst.entry_point.has_value())
        {
            dst.entry_point = src.default_entry_point;
        }
        if (!dst.enable_debug_info.has_value())
        {
            dst.enable_debug_info = src.default_enable_debug_info;
        }
        if (!dst.create_flags.has_value())
        {
            dst.create_flags = src.default_create_flags;
        }
        if (!dst.required_subgroup_size.has_value())
        {
            dst.required_subgroup_size = src.default_required_subgroup_size;
        }

        dst.defines.insert(dst.defines.end(), src.default_defines.begin(), src.default_defines.end());
    }

    PipelineManager::PipelineManager(PipelineManagerInfo info)
    {
        this->object = new ImplPipelineManager{std::move(info)};
    }

    template<typename T>
    void auto_complete_pipeline_name(T & info)
    {
        // For compute pipelines, insert a default name based on filename and entry.
        if (std::holds_alternative<hatsune::ShaderFile>(info.source) && info.name.empty())
        {
            auto const & shader_file = std::get<hatsune::ShaderFile>(info.source);
            info.name = (shader_file.path.string() + "::") + info.entry_point.value();
        }
    }

    auto PipelineManager::add_ray_tracing_pipeline(RayTracingPipelineCompileInfo const & info) -> Result<std::shared_ptr<RayTracingPipeline>>
    {
        auto & impl = *this->object;

        auto modified_info = info;
        std::array shader_infos = {&modified_info.ray_gen_infos,
                                   &modified_info.intersection_infos,
                                   &modified_info.any_hit_infos,
                                   &modified_info.callable_infos,
                                   &modified_info.closest_hit_infos,
                                   &modified_info.miss_hit_infos};
        for (auto & infos : shader_infos)
        {
            for (auto & shader_compile_info : *infos)
            {
                inherit_shader_compile_options(shader_compile_info, impl.info);
            }
        }

        auto pipe_result = impl.create_ray_tracing_pipeline(modified_info);
        if (pipe_result.is_err())
        {
            return Result<std::shared_ptr<RayTracingPipeline>>(pipe_result.m);
        }
        impl.ray_tracing_pipelines.push_back(pipe_result.value());
        if (impl.info.register_null_pipelines_when_first_compile_fails)
        {
            auto result = Result<std::shared_ptr<RayTracingPipeline>>(std::move(pipe_result.value().pipeline_ptr));
            result.m = std::move(pipe_result.m);
            return result;
        }
        else
        {
            return Result<std::shared_ptr<RayTracingPipeline>>(std::move(pipe_result.value().pipeline_ptr));
        }
    }

    auto PipelineManager::add_compute_pipeline(ComputePipelineCompileInfo a_info) -> Result<std::shared_ptr<ComputePipeline>>
    {
        auto & impl = *this->object;

        auto m_info = std::move(a_info);
        inherit_shader_compile_options(m_info, impl.info);
        auto_complete_pipeline_name(m_info);
        auto pipe_result = impl.create_compute_pipeline(m_info);
        if (pipe_result.is_err())
        {
            return Result<std::shared_ptr<ComputePipeline>>(pipe_result.m);
        }
        impl.compute_pipelines.push_back(pipe_result.value());
        if (impl.info.register_null_pipelines_when_first_compile_fails)
        {
            auto result = Result<std::shared_ptr<ComputePipeline>>(std::move(pipe_result.value().pipeline_ptr));
            result.m = std::move(pipe_result.m);
            return result;
        }
        else
        {
            return Result<std::shared_ptr<ComputePipeline>>(std::move(pipe_result.value().pipeline_ptr));
        }
    }

    auto PipelineManager::add_raster_pipeline(RasterPipelineCompileInfo const & info) -> Result<std::shared_ptr<RasterPipeline>>
    {
        auto & impl = *this->object;

        auto modified_info = info;
        auto const modified_shader_compile_infos = std::array<std::optional<ShaderCompileInfo> *, 6>{
            &modified_info.vertex_shader_info,
            &modified_info.tesselation_control_shader_info,
            &modified_info.tesselation_evaluation_shader_info,
            &modified_info.fragment_shader_info,
            &modified_info.mesh_shader_info,
            &modified_info.task_shader_info,
        };
        for (auto * shader_compile_info : modified_shader_compile_infos)
        {
            if (shader_compile_info->has_value())
            {
                inherit_shader_compile_options(shader_compile_info->value(), impl.info);
            }
        }
        auto pipe_result = impl.create_raster_pipeline(modified_info);
        if (pipe_result.is_err())
        {
            return Result<std::shared_ptr<RasterPipeline>>(pipe_result.m);
        }
        impl.raster_pipelines.push_back(pipe_result.value());
        if (impl.info.register_null_pipelines_when_first_compile_fails)
        {
            auto result = Result<std::shared_ptr<RasterPipeline>>(std::move(pipe_result.value().pipeline_ptr));
            result.m = std::move(pipe_result.m);
            return result;
        }
        else
        {
            return Result<std::shared_ptr<RasterPipeline>>(std::move(pipe_result.value().pipeline_ptr));
        }
    }

    void PipelineManager::remove_compute_pipeline(std::shared_ptr<ComputePipeline> const & pipeline)
    {
        auto & impl = *this->object;
        return impl.remove_compute_pipeline(pipeline);
    }

    void PipelineManager::remove_ray_tracing_pipeline(std::shared_ptr<RayTracingPipeline> const & pipeline)
    {
        auto & impl = *this->object;
        return impl.remove_ray_tracing_pipeline(pipeline);
    }

    void PipelineManager::remove_raster_pipeline(std::shared_ptr<RasterPipeline> const & pipeline)
    {
        auto & impl = *this->object;
        return impl.remove_raster_pipeline(pipeline);
    }

    static char const * shader_stage_abbrev(ImplPipelineManager::ShaderStage s)
    {
        switch (s)
        {
        case ImplPipelineManager::ShaderStage::VERT:            return "VERT";
        case ImplPipelineManager::ShaderStage::FRAG:            return "FRAG";
        case ImplPipelineManager::ShaderStage::COMP:            return "COMP";
        case ImplPipelineManager::ShaderStage::TASK:            return "TASK";
        case ImplPipelineManager::ShaderStage::MESH:            return "MESH";
        case ImplPipelineManager::ShaderStage::TESS_CONTROL:    return "TESSC";
        case ImplPipelineManager::ShaderStage::TESS_EVAL:       return "TESSE";
        case ImplPipelineManager::ShaderStage::RAY_GEN:         return "RGEN";
        case ImplPipelineManager::ShaderStage::RAY_ANY_HIT:     return "RAHIT";
        case ImplPipelineManager::ShaderStage::RAY_CLOSEST_HIT: return "RCHIT";
        case ImplPipelineManager::ShaderStage::RAY_MISS:        return "RMISS";
        case ImplPipelineManager::ShaderStage::RAY_INTERSECT:   return "RISEC";
        case ImplPipelineManager::ShaderStage::RAY_CALLABLE:    return "RCALL";
        default:                                                  return "???";
        }
    }

    static u32 count_raster_stages(RasterPipelineCompileInfo const & r)
    {
        u32 n = 0;
        if (r.mesh_shader_info.has_value()) n++;
        if (r.vertex_shader_info.has_value()) n++;
        if (r.tesselation_control_shader_info.has_value()) n++;
        if (r.tesselation_evaluation_shader_info.has_value()) n++;
        if (r.fragment_shader_info.has_value()) n++;
        if (r.task_shader_info.has_value()) n++;
        return n;
    }

    static u32 count_rt_stages(RayTracingPipelineCompileInfo const & rt)
    {
        return static_cast<u32>(rt.ray_gen_infos.size() + rt.intersection_infos.size() +
                                rt.any_hit_infos.size() + rt.callable_infos.size() +
                                rt.closest_hit_infos.size() + rt.miss_hit_infos.size());
    }

    auto PipelineManager::compile_pipelines_parallel(
        std::vector<ComputePipelineCompileInfo> computes,
        std::vector<RasterPipelineCompileInfo> rasters,
        std::vector<RayTracingPipelineCompileInfo> ray_tracings,
        PipelineManagerParallelInfo parallel_info) -> PipelineCompileBatch
    {
        auto & impl = *this->object;

        // Pre-process all infos on the calling thread (same logic as the individual add_* functions).
        for (auto & info : computes)
        {
            inherit_shader_compile_options(info, impl.info);
            auto_complete_pipeline_name(info);
        }
        for (auto & info : rasters)
        {
            auto const modified_shader_compile_infos = std::array<std::optional<ShaderCompileInfo> *, 6>{
                &info.vertex_shader_info, &info.tesselation_control_shader_info,
                &info.tesselation_evaluation_shader_info, &info.fragment_shader_info,
                &info.mesh_shader_info, &info.task_shader_info,
            };
            for (auto * sci : modified_shader_compile_infos)
            {
                if (sci->has_value())
                {
                    inherit_shader_compile_options(sci->value(), impl.info);
                }
            }
        }
        for (auto & info : ray_tracings)
        {
            auto shader_infos = std::array{
                &info.ray_gen_infos, &info.intersection_infos, &info.any_hit_infos,
                &info.callable_infos, &info.closest_hit_infos, &info.miss_hit_infos,
            };
            for (auto * infos : shader_infos)
            {
                for (auto & sci : *infos)
                {
                    inherit_shader_compile_options(sci, impl.info);
                }
            }
        }

        auto const compute_count = static_cast<u32>(computes.size());
        auto const raster_count  = static_cast<u32>(rasters.size());
        auto const rt_count      = static_cast<u32>(ray_tracings.size());
        auto const total         = compute_count + raster_count + rt_count;

        // Count total stages across all pipelines for the progress percentage.
        u32 total_stages = compute_count; // each compute is exactly 1 stage
        for (auto const & r : rasters) total_stages += count_raster_stages(r);
        for (auto const & rt : ray_tracings) total_stages += count_rt_stages(rt);

        // Pre-allocate result arrays (indexed by task_index, overwritten in parallel).
        using ComputeState   = ImplPipelineManager::ComputePipelineState;
        using RasterState    = ImplPipelineManager::RasterPipelineState;
        using RtState        = ImplPipelineManager::RayTracingPipelineState;
        auto compute_states  = std::vector<Result<ComputeState>>(compute_count,  Result<ComputeState>(std::string{"pending"}));
        auto raster_states   = std::vector<Result<RasterState>>(raster_count,   Result<RasterState>(std::string{"pending"}));
        auto rt_states       = std::vector<Result<RtState>>(rt_count,           Result<RtState>(std::string{"pending"}));

        struct ParallelState
        {
            ImplPipelineManager *                impl;
            std::vector<ComputePipelineCompileInfo> * computes;
            std::vector<RasterPipelineCompileInfo> *  rasters;
            std::vector<RayTracingPipelineCompileInfo> * ray_tracings;
            std::vector<Result<ComputeState>> *  compute_states;
            std::vector<Result<RasterState>> *   raster_states;
            std::vector<Result<RtState>> *        rt_states;
            u32 compute_count;
            u32 raster_count;
            u32 total_stages;
            u32 total_pipelines;
            u32 total_workers;
            std::atomic<u32> stage_completed = {};
            std::atomic<u32> stage_cache_hits = {};
            std::atomic<u32> active_workers = {};
            std::mutex print_mtx = {};
            void * print_user_data = {};
            void (*print_fn)(void *, char const *, u32, u32, u32) = {};
        };
        ParallelState state{
            &impl,
            &computes, &rasters, &ray_tracings,
            &compute_states, &raster_states, &rt_states,
            compute_count, raster_count, total_stages, total,
            parallel_info.worker_thread_count,
            {}, {}, {}, {}, parallel_info.print_user_data, parallel_info.print_fn,
        };

        // Expose parallel_info/stage counter to per-pipeline stage dispatches.
        impl.current_parallel_info = &parallel_info;
        impl.current_print_mtx = &state.print_mtx;
        impl.current_completed_stages = &state.stage_completed;
        impl.current_stage_cache_hits = &state.stage_cache_hits;
        impl.current_total_stages = total_stages;

        auto const batch_start = std::chrono::steady_clock::now();
        parallel_info.blocking_parallel_for(
            parallel_info.user_data,
            total,
            &state,
            +[](void * ud, u32 idx, u32 thread_index)
            {
                auto & s = *static_cast<ParallelState *>(ud);
                // A thread that steals work while waiting inside a nested blocking_parallel_for
                // would execute this lambda recursively. Count it only once (outermost entry).
                static thread_local u32 pipeline_depth = 0;
                bool const is_outermost = (pipeline_depth == 0);
                if (is_outermost) { ++s.active_workers; }
                ++pipeline_depth;
                auto const pipeline_t0 = std::chrono::steady_clock::now();
                if (idx < s.compute_count)
                {
                    // Compute pipelines have exactly one stage — print it here.
                    (*s.compute_states)[idx] = s.impl->create_compute_pipeline((*s.computes)[idx]);
                    bool const from_cache = ImplPipelineManager::tl_last_spirv_from_cache;
                    if (from_cache) { ++s.stage_cache_hits; }
                    if (is_outermost && s.print_fn)
                    {
                        // With register_null_pipelines_when_first_compile_fails, a failed compile still
                        // returns is_ok()==true but carries the error text in .m — so treat a non-empty
                        // message as a failure and surface it.
                        auto const & res = (*s.compute_states)[idx];
                        bool const ok = res.is_ok() && res.m.empty();
                        auto const done = ++s.stage_completed;
                        auto const pct = done * 100u / s.total_stages;
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s COMP  %s",
                            pct, ms, status, (*s.computes)[idx].name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                        if (!ok && !res.m.empty())
                            s.print_fn(s.print_user_data, res.m.c_str(), thread_index, 0u, s.total_workers);
                    }
                }
                else if (idx < s.compute_count + s.raster_count)
                {
                    u32 const i = idx - s.compute_count;
                    (*s.raster_states)[i] = s.impl->create_raster_pipeline((*s.rasters)[i]);
                    if (is_outermost && s.print_fn)
                    {
                        bool const ok = (*s.raster_states)[i].is_ok();
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[ -- ] %5ums %-6s %s",
                            ms, ok ? "OK" : "FAIL", (*s.rasters)[i].name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                    }
                }
                else
                {
                    u32 const i = idx - s.compute_count - s.raster_count;
                    (*s.rt_states)[i] = s.impl->create_ray_tracing_pipeline((*s.ray_tracings)[i]);
                    if (is_outermost && s.print_fn)
                    {
                        bool const ok = (*s.rt_states)[i].is_ok();
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[ -- ] %5ums %-6s %s",
                            ms, ok ? "OK" : "FAIL", (*s.ray_tracings)[i].name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                    }
                }
                --pipeline_depth;
                if (is_outermost) { --s.active_workers; }
            });

        if (parallel_info.print_fn)
        {
            auto const total_ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - batch_start).count());
            char buf[128];
            std::snprintf(buf, sizeof(buf), "[done] %5ums  %u/%u stages cached  %u pipelines",
                total_ms, state.stage_cache_hits.load(), state.total_stages, state.total_pipelines);
            std::lock_guard<std::mutex> lock{state.print_mtx};
            parallel_info.print_fn(parallel_info.print_user_data, buf, ~0u, 0u, parallel_info.worker_thread_count);
        }

        // All parallel work done; discard the parallel info.
        impl.current_parallel_info = nullptr;
        impl.current_print_mtx = nullptr;
        impl.current_completed_stages = nullptr;
        impl.current_stage_cache_hits = nullptr;
        impl.current_total_stages = 0;

        // Serial post-processing: register pipeline states and build the public result batch.
        PipelineCompileBatch batch{};
        for (u32 i = 0; i < compute_count; ++i)
        {
            auto & state_result = compute_states[i];
            if (state_result.is_ok())
            {
                auto pub = Result<std::shared_ptr<ComputePipeline>>(state_result.value().pipeline_ptr);
                pub.m = state_result.m;
                batch.compute.push_back(std::move(pub));
                impl.compute_pipelines.push_back(std::move(state_result.value()));
            }
            else
            {
                batch.compute.push_back(Result<std::shared_ptr<ComputePipeline>>(state_result.m));
            }
        }
        for (u32 i = 0; i < raster_count; ++i)
        {
            auto & state_result = raster_states[i];
            if (state_result.is_ok())
            {
                auto pub = Result<std::shared_ptr<RasterPipeline>>(state_result.value().pipeline_ptr);
                pub.m = state_result.m;
                batch.raster.push_back(std::move(pub));
                impl.raster_pipelines.push_back(std::move(state_result.value()));
            }
            else
            {
                batch.raster.push_back(Result<std::shared_ptr<RasterPipeline>>(state_result.m));
            }
        }
        for (u32 i = 0; i < rt_count; ++i)
        {
            auto & state_result = rt_states[i];
            if (state_result.is_ok())
            {
                auto pub = Result<std::shared_ptr<RayTracingPipeline>>(state_result.value().pipeline_ptr);
                pub.m = state_result.m;
                batch.ray_tracing.push_back(std::move(pub));
                impl.ray_tracing_pipelines.push_back(std::move(state_result.value()));
            }
            else
            {
                batch.ray_tracing.push_back(Result<std::shared_ptr<RayTracingPipeline>>(state_result.m));
            }
        }
        return batch;
    }

    void PipelineManager::add_virtual_file(VirtualFileInfo const & virtual_info)
    {
        auto & impl = *this->object;
        impl.add_virtual_file(virtual_info);
    }

    auto PipelineManager::reload_all() -> PipelineReloadResult
    {
        auto & impl = *this->object;
        return impl.reload_all();
    }

    using FileWriteTimeLookupTable = std::unordered_map<std::string, std::filesystem::file_time_type>;

    static auto check_if_sources_changed(std::chrono::file_clock::time_point & last_hotload_time, ShaderFileTimeSet & observed_hotload_files, VirtualFileSet & virtual_files, FileWriteTimeLookupTable & lookup_table) -> bool
    {
        using namespace std::chrono_literals;
        static constexpr auto HOTRELOAD_MIN_TIME = 250ms;

        auto now = std::chrono::file_clock::now();
        using namespace std::chrono_literals;
        if (now - last_hotload_time < HOTRELOAD_MIN_TIME)
        {
            return false;
        }
        last_hotload_time = now;
        bool reload = false;

        auto get_last_file_write_time = [&](std::filesystem::path const & path)
        {
            auto full_path_str = std::filesystem::absolute(path).string();
            auto iter = lookup_table.find(full_path_str);
            if (iter != lookup_table.end())
            {
                return iter->second;
            }
            else
            {
                auto latest_write_time = std::filesystem::last_write_time(path);
                lookup_table[full_path_str] = latest_write_time;
                return latest_write_time;
            }
        };

        for (auto & [path, recorded_write_time] : observed_hotload_files)
        {
            auto path_str = path.string();
            if (virtual_files.contains(path_str))
            {
                auto latest_write_time = virtual_files[path_str].timestamp;
                if (latest_write_time > recorded_write_time)
                {
                    reload = true;
                }
            }
            else // if (std::filesystem::exists(path))
            {
                auto latest_write_time = get_last_file_write_time(path);
                if (latest_write_time > recorded_write_time)
                {
                    reload = true;
                }
            }
            // else
            // {
            //     std::cout << "How?" << std::endl;
            // }
        }
        if (reload)
        {
            for (auto & pair : observed_hotload_files)
            {
                auto path_str = pair.first.string();
                if (virtual_files.contains(path_str))
                {
                    pair.second = virtual_files[path_str].timestamp;
                }
                else if (std::filesystem::exists(pair.first))
                {
                    pair.second = get_last_file_write_time(pair.first);
                }
            }
        }
        return reload;
    };

    static auto layout_mismatch(std::string const & name, std::string const & expected, std::string const & actual) -> std::string
    {
        auto before = std::istringstream{expected};
        auto after = std::istringstream{actual};
        std::string stage, old_field, new_field;
        std::getline(before, stage);
        std::getline(after, new_field);
        do
        {
            old_field.clear();
            new_field.clear();
            std::getline(before, old_field);
            std::getline(after, new_field);
        } while (before && after && old_field == new_field);
        return std::format("{}[{}] incompatible Slang push-data layout; rebuild host parameters.\nOld: {}\nNew: {}",
                           name, stage, old_field, new_field);
    }

    static auto group_mismatch(std::string const & name, std::string const & entry,
                               std::array<u32, 3> expected, std::array<u32, 3> actual) -> std::string
    {
        return std::format("{}[COMP {}] incompatible Slang thread group size: expected {}x{}x{}, got {}x{}x{}; rebuild host dispatch.",
                           name, entry, expected[0], expected[1], expected[2], actual[0], actual[1], actual[2]);
    }

    // Both reload paths commit only after all of this pipeline's stages passed.
    // A registered null pipeline has no baseline until its first successful compile.
    template <typename State>
    static auto apply_reload(State & state, Result<State> & candidate) -> std::optional<PipelineReloadError>
    {
        if (candidate.is_err() || !candidate.value().pipeline_ptr->is_valid())
            return PipelineReloadError{candidate.message()};

        auto & next = candidate.value();
        // Watch the edited source tree even if its ABI was rejected. An edit to
        // a newly introduced include can restore compatibility on the next try.
        state.observed_hotload_files = std::move(next.observed_hotload_files);
        if (state.pipeline_ptr->is_valid() && state.stage_layouts != next.stage_layouts)
        {
            auto const [old_stage, new_stage] = std::ranges::mismatch(state.stage_layouts, next.stage_layouts);
            if (old_stage == state.stage_layouts.end() || new_stage == next.stage_layouts.end())
                return PipelineReloadError{"Incompatible shader stage count"};
            if constexpr (std::is_same_v<State, ImplPipelineManager::ComputePipelineState>)
                if (old_stage->thread_group_size != new_stage->thread_group_size)
                    return PipelineReloadError{group_mismatch(state.info.name, state.info.entry_point.value(),
                                                              old_stage->thread_group_size, new_stage->thread_group_size)};
            return PipelineReloadError{layout_mismatch(state.info.name, old_stage->push_layout, new_stage->push_layout)};
        }
        *state.pipeline_ptr = std::move(*next.pipeline_ptr);
        state.stage_layouts = std::move(next.stage_layouts);
        return std::nullopt;
    }

    auto PipelineManager::reload_all_parallel(PipelineManagerParallelInfo parallel_info) -> PipelineReloadResult
    {
        auto & impl = *this->object;

        // Serial pass: collect which pipelines changed (fast filesystem stat checks).
        auto lookup_table = FileWriteTimeLookupTable{};
        struct ReloadItem { enum class Type { Compute, Raster, RayTracing } type; u32 index; };
        auto work = std::vector<ReloadItem>{};

        for (u32 i = 0; i < impl.compute_pipelines.size(); ++i)
        {
            auto & s = impl.compute_pipelines[i];
            if (check_if_sources_changed(s.last_hotload_time, s.observed_hotload_files, impl.virtual_files, lookup_table))
                work.push_back({ReloadItem::Type::Compute, i});
        }
        for (u32 i = 0; i < impl.raster_pipelines.size(); ++i)
        {
            auto & s = impl.raster_pipelines[i];
            if (check_if_sources_changed(s.last_hotload_time, s.observed_hotload_files, impl.virtual_files, lookup_table))
                work.push_back({ReloadItem::Type::Raster, i});
        }
        for (u32 i = 0; i < impl.ray_tracing_pipelines.size(); ++i)
        {
            auto & s = impl.ray_tracing_pipelines[i];
            if (check_if_sources_changed(s.last_hotload_time, s.observed_hotload_files, impl.virtual_files, lookup_table))
                work.push_back({ReloadItem::Type::RayTracing, i});
        }
        if (work.empty())
            return NoPipelineChanged{};

        using ComputeState   = ImplPipelineManager::ComputePipelineState;
        using RasterState    = ImplPipelineManager::RasterPipelineState;
        using RtState        = ImplPipelineManager::RayTracingPipelineState;

        // Count total stages for the progress percentage.
        u32 total_stages = 0;
        for (auto const & item : work)
        {
            switch (item.type)
            {
            case ReloadItem::Type::Compute:   total_stages += 1; break;
            case ReloadItem::Type::Raster:    total_stages += count_raster_stages(impl.raster_pipelines[item.index].info); break;
            case ReloadItem::Type::RayTracing: total_stages += count_rt_stages(impl.ray_tracing_pipelines[item.index].info); break;
            }
        }

        // Pre-allocate result slots (one per work item).
        auto compute_results  = std::vector<Result<ComputeState>>(impl.compute_pipelines.size(),   Result<ComputeState>(std::string{"pending"}));
        auto raster_results   = std::vector<Result<RasterState>>(impl.raster_pipelines.size(),    Result<RasterState>(std::string{"pending"}));
        auto rt_results       = std::vector<Result<RtState>>(impl.ray_tracing_pipelines.size(),    Result<RtState>(std::string{"pending"}));

        struct ParallelState
        {
            ImplPipelineManager *             impl;
            std::vector<ReloadItem> *          work;
            std::vector<Result<ComputeState>> * compute_results;
            std::vector<Result<RasterState>> *  raster_results;
            std::vector<Result<RtState>> *       rt_results;
            u32 total_stages;
            u32 total_pipelines;
            u32 total_workers;
            std::atomic<u32> stage_completed = {};
            std::atomic<u32> stage_cache_hits = {};
            std::atomic<u32> active_workers = {};
            std::mutex print_mtx = {};
            void * print_user_data = {};
            void (*print_fn)(void *, char const *, u32, u32, u32) = {};
        };
        ParallelState ps{
            &impl, &work, &compute_results, &raster_results, &rt_results,
            total_stages, static_cast<u32>(work.size()), parallel_info.worker_thread_count,
            {}, {}, {}, {}, parallel_info.print_user_data, parallel_info.print_fn,
        };

        impl.current_parallel_info = &parallel_info;
        impl.current_print_mtx = &ps.print_mtx;
        impl.current_completed_stages = &ps.stage_completed;
        impl.current_stage_cache_hits = &ps.stage_cache_hits;
        impl.current_total_stages = total_stages;

        auto const batch_start = std::chrono::steady_clock::now();
        parallel_info.blocking_parallel_for(
            parallel_info.user_data,
            static_cast<u32>(work.size()),
            &ps,
            +[](void * ud, u32 idx, u32 thread_index)
            {
                auto & s = *static_cast<ParallelState *>(ud);
                static thread_local u32 pipeline_depth = 0;
                bool const is_outermost = (pipeline_depth == 0);
                if (is_outermost) { ++s.active_workers; }
                ++pipeline_depth;
                auto const pipeline_t0 = std::chrono::steady_clock::now();
                auto const & item = (*s.work)[idx];
                switch (item.type)
                {
                case ReloadItem::Type::Compute:
                {
                    (*s.compute_results)[item.index] = s.impl->create_compute_pipeline(s.impl->compute_pipelines[item.index].info);
                    bool const from_cache = ImplPipelineManager::tl_last_spirv_from_cache;
                    if (from_cache) { ++s.stage_cache_hits; }
                    if (is_outermost && s.print_fn)
                    {
                        bool const ok = (*s.compute_results)[item.index].is_ok();
                        auto const done = ++s.stage_completed;
                        auto const pct = done * 100u / s.total_stages;
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s COMP  %s",
                            pct, ms, status, s.impl->compute_pipelines[item.index].info.name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                    }
                    break;
                }
                case ReloadItem::Type::Raster:
                    (*s.raster_results)[item.index] = s.impl->create_raster_pipeline(s.impl->raster_pipelines[item.index].info);
                    if (is_outermost && s.print_fn)
                    {
                        bool const ok = (*s.raster_results)[item.index].is_ok();
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[ -- ] %5ums %-6s %s",
                            ms, ok ? "OK" : "FAIL", s.impl->raster_pipelines[item.index].info.name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                    }
                    break;
                case ReloadItem::Type::RayTracing:
                    (*s.rt_results)[item.index] = s.impl->create_ray_tracing_pipeline(s.impl->ray_tracing_pipelines[item.index].info);
                    if (is_outermost && s.print_fn)
                    {
                        bool const ok = (*s.rt_results)[item.index].is_ok();
                        auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - pipeline_t0).count());
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[ -- ] %5ums %-6s %s",
                            ms, ok ? "OK" : "FAIL", s.impl->ray_tracing_pipelines[item.index].info.name.c_str());
                        std::lock_guard<std::mutex> lock{s.print_mtx};
                        s.print_fn(s.print_user_data, buf, thread_index, 0u, s.total_workers);
                    }
                    break;
                }
                --pipeline_depth;
                if (is_outermost) { --s.active_workers; }
            });

        if (parallel_info.print_fn)
        {
            auto const total_ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - batch_start).count());
            char buf[128];
            std::snprintf(buf, sizeof(buf), "[done] %5ums  %u/%u stages cached  %u pipelines",
                total_ms, ps.stage_cache_hits.load(), ps.total_stages, ps.total_pipelines);
            std::lock_guard<std::mutex> lock{ps.print_mtx};
            parallel_info.print_fn(parallel_info.print_user_data, buf, ~0u, 0u, parallel_info.worker_thread_count);
        }

        impl.current_parallel_info = nullptr;
        impl.current_print_mtx = nullptr;
        impl.current_completed_stages = nullptr;
        impl.current_stage_cache_hits = nullptr;
        impl.current_total_stages = 0;

        // Serial pass: apply every valid result, then report the first error if any.
        // Returning at the first error would drop the remaining successful results, while their
        // sources were already marked as seen, so they would stay stale until edited again.
        std::optional<PipelineReloadError> first_error = {};
        auto apply = [&](auto & state, auto & new_pipe)
        {
            if (auto error = apply_reload(state, new_pipe); error && !first_error)
                first_error = std::move(error);
        };
        for (auto const & item : work)
        {
            if (item.type == ReloadItem::Type::Compute)
            {
                apply(impl.compute_pipelines[item.index], compute_results[item.index]);
            }
            else if (item.type == ReloadItem::Type::Raster)
            {
                apply(impl.raster_pipelines[item.index], raster_results[item.index]);
            }
            else
            {
                apply(impl.ray_tracing_pipelines[item.index], rt_results[item.index]);
            }
        }
        if (first_error.has_value())
        {
            return first_error.value();
        }

        return PipelineReloadSuccess{};
    }

    auto PipelineManager::all_pipelines_valid() const -> bool
    {
        auto const & impl = *this->object;
        return impl.all_pipelines_valid();
    }

    ImplPipelineManager::ImplPipelineManager(PipelineManagerInfo && a_info)
        : info{std::move(a_info)}
    {
        this->info.root_paths.emplace_back(HATSUNE_SHADER_INCLUDE_DIR);
        if (!this->info.default_entry_point.has_value())
        {
            this->info.default_entry_point = std::optional<std::string>{"main"};
        }
        if (!this->info.default_enable_debug_info.has_value())
        {
            this->info.default_enable_debug_info = {false};
        }
    }

    auto ImplPipelineManager::create_ray_tracing_pipeline(RayTracingPipelineCompileInfo const & a_info) -> Result<RayTracingPipelineState>
    {
        if ((info.device.properties().implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE) == ImplicitFeatureFlagBits::NONE)
        {
            return Result<RayTracingPipelineState>(std::string_view{"Device does not support ray tracing pipelines"});
        }
        if (a_info.push_data_size > hatsune::MAX_PUSH_DATA_SIZE)
        {
            return Result<RayTracingPipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" exceeds the maximum size of ") + std::to_string(hatsune::MAX_PUSH_DATA_SIZE));
        }
        if (a_info.push_data_size % 4 != 0)
        {
            return Result<RayTracingPipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" is not a multiple of 4(bytes)"));
        }
        auto pipe_result = RayTracingPipelineState{
            .pipeline_ptr = std::make_shared<RayTracingPipeline>(),
            .info = a_info,
            .last_hotload_time = std::chrono::file_clock::now(),
            .observed_hotload_files = {},
        };
        auto ray_tracing_pipeline_info = RayTracingPipelineInfo{
            .ray_gen_shaders = {},
            .intersection_shaders = {},
            .any_hit_shaders = {},
            .callable_shaders = {},
            .closest_hit_shaders = {},
            .miss_hit_shaders = {},
            .shader_groups = {a_info.shader_groups_infos.data(), a_info.shader_groups_infos.size()},
            .max_ray_recursion_depth = a_info.max_ray_recursion_depth,
            .push_data_size = a_info.push_data_size,
            .name = a_info.name,
        };
        auto ray_gen_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto intersection_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto any_hit_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto callable_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto closest_hit_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto miss_hit_spirv_result = std::vector<hatsune::Result<std::vector<unsigned int>>>();
        auto ray_gen_shader_infos = std::vector<ShaderInfo>{};
        auto intersection_shader_infos = std::vector<ShaderInfo>{};
        auto any_hit_shader_infos = std::vector<ShaderInfo>{};
        auto callable_shader_infos = std::vector<ShaderInfo>{};
        auto closest_hit_shader_infos = std::vector<ShaderInfo>{};
        auto miss_hit_shader_infos = std::vector<ShaderInfo>{};
        using ElemT = std::tuple<std::vector<ShaderCompileInfo> *, std::vector<ShaderInfo> *, std::vector<hatsune::Result<std::vector<unsigned int>>> *, ShaderStage>;
        auto const result_shader_compile_infos = std::array<ElemT, 6>{
            ElemT{&pipe_result.info.ray_gen_infos, &ray_gen_shader_infos, &ray_gen_spirv_result, ShaderStage::RAY_GEN},
            ElemT{&pipe_result.info.intersection_infos, &intersection_shader_infos, &intersection_spirv_result, ShaderStage::RAY_INTERSECT},
            ElemT{&pipe_result.info.any_hit_infos, &any_hit_shader_infos, &any_hit_spirv_result, ShaderStage::RAY_ANY_HIT},
            ElemT{&pipe_result.info.callable_infos, &callable_shader_infos, &callable_spirv_result, ShaderStage::RAY_CALLABLE},
            ElemT{&pipe_result.info.closest_hit_infos, &closest_hit_shader_infos, &closest_hit_spirv_result, ShaderStage::RAY_CLOSEST_HIT},
            ElemT{&pipe_result.info.miss_hit_infos, &miss_hit_shader_infos, &miss_hit_spirv_result, ShaderStage::RAY_MISS},
        };

        // Pre-size all per-group spv result vectors so parallel writes are by index (no push_back races).
        for (auto [infos, shader_infos, spv_results, stage] : result_shader_compile_infos)
            spv_results->assign(infos->size(), hatsune::Result<std::vector<unsigned int>>(std::string{"pending"}));

        // Flatten all shaders across all stage groups into a single list for parallel dispatch.
        struct RtStageWork
        {
            ShaderCompileInfo compile_info;
            ShaderStage stage;
            StageMetadata metadata;
            hatsune::Result<std::vector<unsigned int>> * spv_dest;
        };
        auto rt_active_stages = std::vector<RtStageWork>{};
        for (auto [infos, shader_infos, spv_results, stage] : result_shader_compile_infos)
        {
            for (u32 j = 0; j < static_cast<u32>(infos->size()); ++j)
                rt_active_stages.push_back({(*infos)[j], stage, {}, &(*spv_results)[j]});
        }

        if (rt_active_stages.size() > 1 && this->current_parallel_info && this->current_parallel_info->blocking_parallel_for)
        {
            struct RtState { ImplPipelineManager * impl; std::vector<RtStageWork> * work; std::string const * name; u32 push_data_size; };
            RtState rs{this, &rt_active_stages, &pipe_result.info.name, a_info.push_data_size};
            this->current_parallel_info->blocking_parallel_for(
                this->current_parallel_info->user_data,
                static_cast<u32>(rt_active_stages.size()), &rs,
                +[](void * ud, u32 i, u32 thread_index)
                {
                    auto & s = *static_cast<RtState *>(ud);
                    auto & w = (*s.work)[i];
                    auto const t0 = std::chrono::steady_clock::now();
                    *w.spv_dest = s.impl->get_spirv(w.compile_info, *s.name, w.stage, s.push_data_size, w.metadata);
                    bool const from_cache = ImplPipelineManager::tl_last_spirv_from_cache;
                    auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                    auto * completed = s.impl->current_completed_stages;
                    auto * cache_hits = s.impl->current_stage_cache_hits;
                    auto * print_mtx = s.impl->current_print_mtx;
                    auto const * pi = s.impl->current_parallel_info;
                    if (from_cache && cache_hits) { ++(*cache_hits); }
                    if (completed && print_mtx && pi && pi->print_fn)
                    {
                        bool const ok = w.spv_dest->is_ok();
                        auto const done = ++(*completed);
                        auto const pct = done * 100u / s.impl->current_total_stages;
                        char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s %-5s %s",
                            pct, ms, status, shader_stage_abbrev(w.stage), s.name->c_str());
                        std::lock_guard<std::mutex> lock{*print_mtx};
                        pi->print_fn(pi->print_user_data, buf, thread_index, 0u, pi->worker_thread_count);
                        if (!ok)
                            pi->print_fn(pi->print_user_data, w.spv_dest->message().c_str(), thread_index, 0u, pi->worker_thread_count);
                    }
                });
        }
        else
        {
            for (auto & w : rt_active_stages)
            {
                auto const t0 = std::chrono::steady_clock::now();
                *w.spv_dest = get_spirv(w.compile_info, pipe_result.info.name, w.stage, a_info.push_data_size, w.metadata);
                bool const from_cache = tl_last_spirv_from_cache;
                auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                if (from_cache && current_stage_cache_hits) { ++(*current_stage_cache_hits); }
                if (current_completed_stages && current_print_mtx && current_parallel_info && current_parallel_info->print_fn)
                {
                    bool const ok = w.spv_dest->is_ok();
                    auto const done = ++(*current_completed_stages);
                    auto const pct = done * 100u / current_total_stages;
                    char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                    char buf[288];
                    std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s %-5s %s",
                        pct, ms, status, shader_stage_abbrev(w.stage), pipe_result.info.name.c_str());
                    std::lock_guard<std::mutex> lock{*current_print_mtx};
                    current_parallel_info->print_fn(current_parallel_info->print_user_data, buf, ~0u, 0u, current_parallel_info->worker_thread_count);
                    if (!ok)
                        current_parallel_info->print_fn(current_parallel_info->print_user_data, w.spv_dest->message().c_str(), ~0u, 0u, current_parallel_info->worker_thread_count);
                }
            }
        }
        for (auto & w : rt_active_stages) pipe_result.add_stage(w.metadata);

        // Check results and build final shader infos in group order (order matters for SBT indices).
        for (auto [pipe_result_shader_info, final_shader_info, spv_results, stage] : result_shader_compile_infos)
        {
            for (u32 j = 0; j < static_cast<u32>(pipe_result_shader_info->size()); ++j)
            {
                auto & spv_result = (*spv_results)[j];
                auto & shader_compile_info = (*pipe_result_shader_info)[j];
                if (spv_result.is_err())
                {
                    if (this->info.register_null_pipelines_when_first_compile_fails)
                    {
                        auto result = Result<RayTracingPipelineState>(pipe_result);
                        result.m = spv_result.message();
                        return result;
                    }
                    else
                    {
                        return Result<RayTracingPipelineState>(spv_result.message());
                    }
                }
                final_shader_info->push_back(hatsune::ShaderInfo{
                    .byte_code = spv_result.value().data(),
                    .byte_code_size = static_cast<u32>(spv_result.value().size()),
                    .create_flags = shader_compile_info.create_flags.value_or(ShaderCreateFlagBits::NONE),
                    .required_subgroup_size =
                        shader_compile_info.required_subgroup_size,
                });
            }
        }

        ray_tracing_pipeline_info.ray_gen_shaders = {ray_gen_shader_infos.data(), ray_gen_shader_infos.size()};
        ray_tracing_pipeline_info.intersection_shaders = {intersection_shader_infos.data(), intersection_shader_infos.size()};
        ray_tracing_pipeline_info.any_hit_shaders = {any_hit_shader_infos.data(), any_hit_shader_infos.size()};
        ray_tracing_pipeline_info.callable_shaders = {callable_shader_infos.data(), callable_shader_infos.size()};
        ray_tracing_pipeline_info.closest_hit_shaders = {closest_hit_shader_infos.data(), closest_hit_shader_infos.size()};
        ray_tracing_pipeline_info.miss_hit_shaders = {miss_hit_shader_infos.data(), miss_hit_shader_infos.size()};

        (*pipe_result.pipeline_ptr) = this->info.device.create_ray_tracing_pipeline(ray_tracing_pipeline_info);
        return Result<RayTracingPipelineState>(std::move(pipe_result));
    }

    auto ImplPipelineManager::create_compute_pipeline(ComputePipelineCompileInfo const & a_info) -> Result<ComputePipelineState>
    {
        if (a_info.push_data_size > hatsune::MAX_PUSH_DATA_SIZE)
        {
            return Result<ComputePipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" exceeds the maximum size of ") + std::to_string(hatsune::MAX_PUSH_DATA_SIZE));
        }
        if (a_info.push_data_size % 4 != 0)
        {
            return Result<ComputePipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" is not a multiple of 4(bytes)"));
        }
        auto pipe_result = ComputePipelineState{
            .pipeline_ptr = std::make_shared<ComputePipeline>(),
            .info = a_info,
            .last_hotload_time = std::chrono::file_clock::now(),
            .observed_hotload_files = {},
        };
        StageMetadata metadata;
        auto spirv_result = get_spirv(to_shader_compile_info(pipe_result.info), pipe_result.info.name, ShaderStage::COMP,
                                      a_info.push_data_size, metadata, a_info.expected_thread_group_size);
        pipe_result.add_stage(metadata);
        if (spirv_result.is_err())
        {
            if (this->info.register_null_pipelines_when_first_compile_fails)
            {
                auto result = Result<ComputePipelineState>(pipe_result);
                result.m = spirv_result.message();
                return result;
            }
            else
            {
                return Result<ComputePipelineState>(spirv_result.message());
            }
        }
        (*pipe_result.pipeline_ptr) = this->info.device.create_compute_pipeline({
            .shader_info = {
                .byte_code = spirv_result.value().data(),
                .byte_code_size = static_cast<u32>(spirv_result.value().size()),
                .create_flags = a_info.create_flags.value_or(ShaderCreateFlagBits::NONE),
                .required_subgroup_size =
                    a_info.required_subgroup_size,
                .entry_point = "main",
            },
            .push_data_size = a_info.push_data_size,
            .name = a_info.name.c_str(),
        });
        return Result<ComputePipelineState>(std::move(pipe_result));
    }

    auto ImplPipelineManager::create_raster_pipeline(RasterPipelineCompileInfo const & a_info) -> Result<RasterPipelineState>
    {
        if (a_info.push_data_size > hatsune::MAX_PUSH_DATA_SIZE)
        {
            return Result<RasterPipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" exceeds the maximum size of ") + std::to_string(hatsune::MAX_PUSH_DATA_SIZE));
        }
        if (a_info.push_data_size % 4 != 0)
        {
            return Result<RasterPipelineState>(std::string("push data size of ") + std::to_string(a_info.push_data_size) + std::string(" is not a multiple of 4(bytes)"));
        }
        auto pipe_result = RasterPipelineState{
            .pipeline_ptr = std::make_shared<RasterPipeline>(),
            .info = a_info,
            .last_hotload_time = std::chrono::file_clock::now(),
            .observed_hotload_files = {},
        };
        auto raster_pipeline_info = RasterPipelineInfo{
            .color_attachments = {a_info.color_attachments.data(), a_info.color_attachments.size()},
            .depth_test = a_info.depth_test,
            .tesselation = a_info.tesselation,
            .raster = a_info.raster,
            .push_data_size = a_info.push_data_size,
            .name = a_info.name,
        };
        auto vertex_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        auto fragment_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        auto tesselation_control_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        auto tesselation_evaluation_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        auto task_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        auto mesh_spirv_result = hatsune::Result<std::vector<unsigned int>>("useless string");
        using ElemT = std::tuple<std::optional<ShaderCompileInfo> *, std::optional<ShaderInfo> *, hatsune::Result<std::vector<unsigned int>> *, ShaderStage>;
        auto const result_shader_compile_infos = std::array<ElemT, 6>{
            ElemT{&pipe_result.info.vertex_shader_info, &raster_pipeline_info.vertex_shader_info, &vertex_spirv_result, ShaderStage::VERT},
            ElemT{&pipe_result.info.fragment_shader_info, &raster_pipeline_info.fragment_shader_info, &fragment_spirv_result, ShaderStage::FRAG},
            ElemT{&pipe_result.info.tesselation_control_shader_info, &raster_pipeline_info.tesselation_control_shader_info, &tesselation_control_spirv_result, ShaderStage::TESS_CONTROL},
            ElemT{&pipe_result.info.tesselation_evaluation_shader_info, &raster_pipeline_info.tesselation_evaluation_shader_info, &tesselation_evaluation_spirv_result, ShaderStage::TESS_EVAL},
            ElemT{&pipe_result.info.task_shader_info, &raster_pipeline_info.task_shader_info, &task_spirv_result, ShaderStage::TASK},
            ElemT{&pipe_result.info.mesh_shader_info, &raster_pipeline_info.mesh_shader_info, &mesh_spirv_result, ShaderStage::MESH},
        };
        // Collect active stages for parallel (or serial) SPIR-V compilation.
        struct RasterStageWork
        {
            ShaderCompileInfo compile_info;
            ShaderStage stage;
            StageMetadata metadata;
            hatsune::Result<std::vector<unsigned int>> * spv_dest;
        };
        auto raster_active_stages = std::vector<RasterStageWork>{};
        for (auto [psi, fsi, spv_result, stage] : result_shader_compile_infos)
        {
            if (psi->has_value())
                raster_active_stages.push_back({psi->value(), stage, {}, spv_result});
        }

        if (raster_active_stages.size() > 1 && this->current_parallel_info && this->current_parallel_info->blocking_parallel_for)
        {
            struct StState { ImplPipelineManager * impl; std::vector<RasterStageWork> * work; std::string const * pipe_name; u32 push_data_size; };
            StState ss{this, &raster_active_stages, &pipe_result.info.name, a_info.push_data_size};
            this->current_parallel_info->blocking_parallel_for(
                this->current_parallel_info->user_data,
                static_cast<u32>(raster_active_stages.size()), &ss,
                +[](void * ud, u32 i, u32 thread_index)
                {
                    auto & s = *static_cast<StState *>(ud);
                    auto & w = (*s.work)[i];
                    auto const t0 = std::chrono::steady_clock::now();
                    *w.spv_dest = s.impl->get_spirv(w.compile_info, *s.pipe_name, w.stage, s.push_data_size, w.metadata);
                    bool const from_cache = ImplPipelineManager::tl_last_spirv_from_cache;
                    auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                    auto * completed = s.impl->current_completed_stages;
                    auto * cache_hits = s.impl->current_stage_cache_hits;
                    auto * print_mtx = s.impl->current_print_mtx;
                    auto const * pi = s.impl->current_parallel_info;
                    if (from_cache && cache_hits) { ++(*cache_hits); }
                    if (completed && print_mtx && pi && pi->print_fn)
                    {
                        bool const ok = w.spv_dest->is_ok();
                        auto const done = ++(*completed);
                        auto const pct = done * 100u / s.impl->current_total_stages;
                        char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                        char buf[288];
                        std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s %-5s %s",
                            pct, ms, status, shader_stage_abbrev(w.stage), s.pipe_name->c_str());
                        std::lock_guard<std::mutex> lock{*print_mtx};
                        pi->print_fn(pi->print_user_data, buf, thread_index, 0u, pi->worker_thread_count);
                    }
                });
        }
        else
        {
            for (auto & w : raster_active_stages)
            {
                auto const t0 = std::chrono::steady_clock::now();
                *w.spv_dest = get_spirv(w.compile_info, pipe_result.info.name, w.stage, a_info.push_data_size, w.metadata);
                bool const from_cache = tl_last_spirv_from_cache;
                auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
                if (from_cache && current_stage_cache_hits) { ++(*current_stage_cache_hits); }
                if (current_completed_stages && current_print_mtx && current_parallel_info && current_parallel_info->print_fn)
                {
                    bool const ok = w.spv_dest->is_ok();
                    auto const done = ++(*current_completed_stages);
                    auto const pct = done * 100u / current_total_stages;
                    char const * status = ok ? (from_cache ? "CACHED" : "OK") : "FAIL";
                    char buf[288];
                    std::snprintf(buf, sizeof(buf), "[%3u%%] %5ums %-6s %-5s %s",
                        pct, ms, status, shader_stage_abbrev(w.stage), pipe_result.info.name.c_str());
                    std::lock_guard<std::mutex> lock{*current_print_mtx};
                    current_parallel_info->print_fn(current_parallel_info->print_user_data, buf, ~0u, 0u, current_parallel_info->worker_thread_count);
                }
            }
        }
        for (auto & w : raster_active_stages) pipe_result.add_stage(w.metadata);

        // Check results and assign shader infos (serial, original order preserved).
        for (auto [pipe_result_shader_info, final_shader_info, spv_result, stage] : result_shader_compile_infos)
        {
            if (pipe_result_shader_info->has_value())
            {
                if (spv_result->is_err())
                {
                    if (this->info.register_null_pipelines_when_first_compile_fails)
                    {
                        auto result = Result<RasterPipelineState>(pipe_result);
                        result.m = spv_result->message();
                        return result;
                    }
                    else
                    {
                        return Result<RasterPipelineState>(spv_result->message());
                    }
                }
                *final_shader_info = hatsune::ShaderInfo{
                    .byte_code = spv_result->value().data(),
                    .byte_code_size = static_cast<u32>(spv_result->value().size()),
                    .create_flags = pipe_result_shader_info->value().create_flags.value_or(ShaderCreateFlagBits::NONE),
                    .required_subgroup_size =
                        pipe_result_shader_info->value().required_subgroup_size,
                };
            }
        }
        (*pipe_result.pipeline_ptr) = this->info.device.create_raster_pipeline(raster_pipeline_info);
        return Result<RasterPipelineState>(std::move(pipe_result));
    }

    void ImplPipelineManager::remove_ray_tracing_pipeline(std::shared_ptr<RayTracingPipeline> const & pipeline)
    {
        auto pipeline_iter = std::find_if(
            this->ray_tracing_pipelines.begin(),
            this->ray_tracing_pipelines.end(),
            [&pipeline](RayTracingPipelineState const & other)
            {
                return pipeline.get() == other.pipeline_ptr.get();
            });
        if (pipeline_iter == this->ray_tracing_pipelines.end())
        {
            return;
        }
        this->ray_tracing_pipelines.erase(pipeline_iter);
    }

    void ImplPipelineManager::remove_compute_pipeline(std::shared_ptr<ComputePipeline> const & pipeline)
    {
        auto pipeline_iter = std::find_if(
            this->compute_pipelines.begin(),
            this->compute_pipelines.end(),
            [&pipeline](ComputePipelineState const & other)
            {
                return pipeline.get() == other.pipeline_ptr.get();
            });
        if (pipeline_iter == this->compute_pipelines.end())
        {
            return;
        }
        this->compute_pipelines.erase(pipeline_iter);
    }

    void ImplPipelineManager::remove_raster_pipeline(std::shared_ptr<RasterPipeline> const & pipeline)
    {
        auto pipeline_iter = std::find_if(
            this->raster_pipelines.begin(),
            this->raster_pipelines.end(),
            [&pipeline](RasterPipelineState const & other)
            {
                return pipeline.get() == other.pipeline_ptr.get();
            });
        if (pipeline_iter == this->raster_pipelines.end())
        {
            return;
        }
        this->raster_pipelines.erase(pipeline_iter);
    }

    void ImplPipelineManager::add_virtual_file(VirtualFileInfo const & virtual_info)
    {
        virtual_files[virtual_info.name] = VirtualFileState{
            .contents = virtual_info.contents,
            .timestamp = std::chrono::file_clock::now(),
        };
        auto & virtual_file = virtual_files.at(virtual_info.name);
        if (this->info.custom_preprocessor)
        {
            this->info.custom_preprocessor(virtual_file.contents, virtual_info.name);
        }
        shader_preprocess(virtual_file.contents, virtual_info.name);
    }

    auto ImplPipelineManager::reload_all() -> PipelineReloadResult
    {
        bool reloaded = false;
        auto const t0 = std::chrono::steady_clock::now();

        // Optimization for caching the write times so that multiple pipelines don't check the
        // filesystem for the same file's write-time. Filesystem checks are really slow...
        auto lookup_table = FileWriteTimeLookupTable{};

        auto reload = [&](auto & pipelines, auto create) -> std::optional<PipelineReloadError>
        {
            for (auto & state : pipelines)
            {
                if (!check_if_sources_changed(state.last_hotload_time, state.observed_hotload_files, virtual_files, lookup_table))
                    continue;
                reloaded = true;
                auto candidate = (this->*create)(state.info);
                if (auto error = apply_reload(state, candidate))
                    return error;
            }
            return std::nullopt;
        };
        if (auto error = reload(compute_pipelines, &ImplPipelineManager::create_compute_pipeline))
            return *error;
        if (auto error = reload(raster_pipelines, &ImplPipelineManager::create_raster_pipeline))
            return *error;
        if (auto error = reload(ray_tracing_pipelines, &ImplPipelineManager::create_ray_tracing_pipeline))
            return *error;

        if (reloaded)
        {
            auto const ms = static_cast<u32>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
            std::printf("[reload_all] %5ums\n", ms);
            return PipelineReloadSuccess{};
        }
        else
        {
            return NoPipelineChanged{};
        }
    }

    auto ImplPipelineManager::all_pipelines_valid() const -> bool
    {
        for (RasterPipelineState const & raster_pipeline_state : this->raster_pipelines)
        {
            if (!raster_pipeline_state.pipeline_ptr->is_valid())
            {
                return false;
            }
        }

        for (ComputePipelineState const & compute_pipeline_state : this->compute_pipelines)
        {
            if (!compute_pipeline_state.pipeline_ptr->is_valid())
            {
                return false;
            }
        }

        for (RayTracingPipelineState const & raytracing_pipeline_state : this->ray_tracing_pipelines)
        {
            if (!raytracing_pipeline_state.pipeline_ptr->is_valid())
            {
                return false;
            }
        }
        return true;
    }

    auto ImplPipelineManager::hash_shader_info(std::string const & source_string, ShaderCompileInfo const & compile_options, ImplPipelineManager::ShaderStage shader_stage, u32 push_data_size) -> uint64_t
    {
        auto result = uint64_t{};

        // A plain xor based combine lets equal parts cancel out (e.g. two defines with the same value),
        // which made different compile options share a cache entry. This mixes in the running hash.
        auto hash_combine = [](uint64_t h1, uint64_t h2) -> uint64_t
        {
            return h1 ^ (h2 + 0x9e3779b97f4a7c15ull + (h1 << 6) + (h1 >> 2));
        };

        auto hash_shader_compile_options = [this, &hash_combine](ShaderCompileInfo const & options) -> uint64_t
        {
            auto result = uint64_t{};
            if (options.entry_point.has_value())
            {
                result = hash_combine(result, std::hash<std::string>{}(options.entry_point.value()));
            }
            for (auto const & path : this->info.root_paths)
            {
                result = hash_combine(result, std::hash<std::string>{}(path.string()));
            }
            for (auto const & define : options.defines)
            {
                result = hash_combine(result, std::hash<std::string>{}(define.name));
                result = hash_combine(result, std::hash<std::string>{}(define.value));
            }
            if (options.enable_debug_info.has_value())
            {
                result = hash_combine(result, std::hash<uint32_t>{}(static_cast<uint32_t>(options.enable_debug_info.value())));
            }
            return result;
        };

        result = hash_combine(result, std::hash<std::string>{}(source_string));
        result = hash_combine(result, hash_shader_compile_options(compile_options));
        result = hash_combine(result, std::hash<uint32_t>{}(static_cast<uint32_t>(shader_stage)));

        // Cached SPIR-V bypasses Slang reflection. A smaller host range must be
        // validated independently even when the shader itself has not changed.
        return hash_combine(result, push_data_size);
    }

    static constexpr auto CACHE_FILE_MAGIC_NUMBER = std::bit_cast<uint64_t>(std::to_array("hsnpipe"));
    // Hatsune Slang-only cache.
    static constexpr auto CACHE_FILE_VERSION = uint64_t{5};
    // Sanity limits for reading cache files, anything above is treated as a corrupt file.
    static constexpr auto CACHE_FILE_MAX_STRING_SIZE = uint64_t{1} << 26;
    static constexpr auto CACHE_FILE_MAX_SPIRV_SIZE = uint64_t{1} << 30;

    struct ShaderCacheFileHeader
    {
        uint64_t magic_number;
        uint64_t version;
        uint64_t dependency_n;
        uint64_t spirv_size;
        uint64_t layout_size;
        std::array<u32, 3> thread_group_size;
    };

    void ImplPipelineManager::save_shader_cache(std::filesystem::path const & cache_folder, uint64_t shader_info_hash, std::vector<u32> const & spirv, StageMetadata const & metadata)
    {
        std::filesystem::create_directories(cache_folder);
        // Written to a temporary file first and renamed when complete, so that a crash or a concurrent
        // writer can never leave a partially written cache file behind under the final name.
        auto const final_path = cache_folder / std::filesystem::path{std::to_string(shader_info_hash)};
        auto const temp_path = cache_folder / std::filesystem::path{
            std::to_string(shader_info_hash) + "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + ".tmp"};
        auto out_file = std::ofstream{temp_path, std::ios::binary};
        auto header = ShaderCacheFileHeader{};
        header.magic_number = CACHE_FILE_MAGIC_NUMBER;
        header.version = CACHE_FILE_VERSION;
        header.dependency_n = metadata.dependencies.size();
        header.layout_size = metadata.layout.push_layout.size();
        header.thread_group_size = metadata.layout.thread_group_size;
        header.spirv_size = spirv.size() * sizeof(u32);

        out_file.write(reinterpret_cast<char const *>(&header), sizeof(header));
        out_file.write(metadata.layout.push_layout.data(), static_cast<std::streamsize>(header.layout_size));
        for (auto const & [path, time_point] : metadata.dependencies)
        {
            auto flags = uint64_t{};
            auto path_string = path.string();
            auto path_string_size = uint64_t{path_string.size()};
            auto virtual_file_iter = virtual_files.find(path_string);
            bool is_virtual_file = virtual_file_iter != virtual_files.end();
            flags |= (static_cast<uint64_t>(is_virtual_file) << 0ull);
            auto time_since_epoch = time_point.time_since_epoch().count();
            out_file.write(reinterpret_cast<char const *>(&flags), sizeof(flags));
            out_file.write(reinterpret_cast<char const *>(&path_string_size), sizeof(path_string_size));
            out_file.write(path_string.data(), static_cast<std::streamsize>(path_string.size()));
            if (is_virtual_file)
            {
                auto const & virtual_file_contents = virtual_file_iter->second.contents;
                auto virtual_file_size = uint64_t{virtual_file_contents.size()};
                out_file.write(reinterpret_cast<char const *>(&virtual_file_size), sizeof(virtual_file_size));
                out_file.write(virtual_file_contents.data(), static_cast<std::streamsize>(virtual_file_contents.size()));
            }
            else
            {
                out_file.write(reinterpret_cast<char const *>(&time_since_epoch), sizeof(time_since_epoch));
            }
        }
        out_file.write(reinterpret_cast<char const *>(spirv.data()), static_cast<std::streamsize>(header.spirv_size));
        out_file.close();
        auto ec = std::error_code{};
        if (out_file.good())
        {
            std::filesystem::rename(temp_path, final_path, ec);
        }
        if (!out_file.good() || ec)
        {
            std::filesystem::remove(temp_path, ec);
        }
    }

    auto ImplPipelineManager::try_load_shader_cache(std::filesystem::path const & cache_folder, uint64_t shader_info_hash, StageMetadata & metadata) -> Result<std::vector<u32>>
    {
        auto in_file = std::ifstream{cache_folder / std::filesystem::path{std::to_string(shader_info_hash)}, std::ios::binary};
        if (in_file.good())
        {
            auto const bad_cache_file = Result<std::vector<u32>>(std::string_view{"bad cache file"});
            auto header = ShaderCacheFileHeader{};
            in_file.read(reinterpret_cast<char *>(&header), sizeof(header));
            if (!in_file.good() || header.magic_number != CACHE_FILE_MAGIC_NUMBER)
            {
                return Result<std::vector<u32>>(std::string_view{"bad cache file"});
            }
            if (header.version != CACHE_FILE_VERSION)
            {
                return Result<std::vector<u32>>(std::string_view{"needs update"});
            }

            if (header.layout_size == 0 || header.layout_size > CACHE_FILE_MAX_STRING_SIZE)
                return bad_cache_file;
            metadata.layout.thread_group_size = header.thread_group_size;
            metadata.layout.push_layout.resize(header.layout_size);
            if (!in_file.read(metadata.layout.push_layout.data(), static_cast<std::streamsize>(header.layout_size)))
                return bad_cache_file;

            for (uint64_t dep_i = 0; dep_i < header.dependency_n; ++dep_i)
            {
                auto flags = uint64_t{};
                auto path = std::filesystem::path{};
                auto time_since_epoch = std::chrono::system_clock::rep{};
                auto path_string = std::string{};
                auto path_string_size = uint64_t{};
                in_file.read(reinterpret_cast<char *>(&flags), sizeof(flags));
                auto is_virtual_file = ((flags >> 0) & 1) != 0;
                in_file.read(reinterpret_cast<char *>(&path_string_size), sizeof(path_string_size));
                if (!in_file.good() || path_string_size > CACHE_FILE_MAX_STRING_SIZE)
                {
                    return bad_cache_file;
                }
                path_string.resize(path_string_size);
                in_file.read(path_string.data(), static_cast<std::streamsize>(path_string_size));
                if (!in_file.good())
                {
                    return bad_cache_file;
                }
                path = path_string;
                if (is_virtual_file)
                {
                    auto virtual_file_contents = std::string{};
                    auto virtual_file_size = uint64_t{};

                    in_file.read(reinterpret_cast<char *>(&virtual_file_size), sizeof(virtual_file_size));
                    if (!in_file.good() || virtual_file_size > CACHE_FILE_MAX_STRING_SIZE)
                    {
                        return bad_cache_file;
                    }
                    virtual_file_contents.resize(virtual_file_size);
                    in_file.read(virtual_file_contents.data(), static_cast<std::streamsize>(virtual_file_size));
                    if (!in_file.good())
                    {
                        return bad_cache_file;
                    }

                    auto virtual_file_iter = virtual_files.find(path_string);
                    if (virtual_file_iter == virtual_files.end())
                    {
                        return Result<std::vector<u32>>(std::string_view{"needs update"});
                    }
                    if (virtual_file_iter->second.contents != virtual_file_contents)
                    {
                        return Result<std::vector<u32>>(std::string_view{"needs update"});
                    }
                }
                else
                {
                    in_file.read(reinterpret_cast<char *>(&time_since_epoch), sizeof(time_since_epoch));
                    if (!in_file.good())
                    {
                        return bad_cache_file;
                    }
                    if (!std::filesystem::exists(path))
                    {
                        return Result<std::vector<u32>>(std::string_view{"needs update"});
                    }
                    auto write_time = std::filesystem::last_write_time(path);
                    if (write_time.time_since_epoch().count() > time_since_epoch)
                    {
                        return Result<std::vector<u32>>(std::string_view{"needs update"});
                    }
                }
                // NOTE(grundlett): Setting the time to now is fine, as we successfully handle
                // any temporal changes above. This is a bus sus tho.
                metadata.dependencies.insert({path, std::chrono::file_clock::now()});
            }

            if (header.spirv_size == 0 || header.spirv_size % sizeof(u32) != 0 || header.spirv_size > CACHE_FILE_MAX_SPIRV_SIZE)
            {
                return bad_cache_file;
            }
            auto spirv = std::vector<u32>{};
            spirv.resize(header.spirv_size / sizeof(u32));
            in_file.read(reinterpret_cast<char *>(spirv.data()), static_cast<std::streamsize>(header.spirv_size));
            if (static_cast<uint64_t>(in_file.gcount()) != header.spirv_size)
            {
                return bad_cache_file;
            }
            return Result<std::vector<u32>>{spirv};
        }
        return Result<std::vector<u32>>(std::string_view{"no cache found"});
    }

    auto ImplPipelineManager::get_spirv(ShaderCompileInfo const & shader_info, std::string const & debug_name_opt, ShaderStage shader_stage, u32 push_data_size,
                                        StageMetadata & metadata, std::optional<std::array<u32, 3>> expected_group) -> Result<std::vector<u32>>
    {
        // Do not include the host contract in the shader cache key. A cache hit
        // must satisfy the calling stage's current expectations, just like fresh SPIR-V.
        auto validate_layout = [&]() -> std::optional<std::string>
        {
            if (expected_group && *expected_group != metadata.layout.thread_group_size)
                return group_mismatch(debug_name_opt, shader_info.entry_point.value(), *expected_group, metadata.layout.thread_group_size);
            if (!shader_info.expected_push_layout)
                return {};
            auto const expected = std::format("{} {}{}", shader_stage_abbrev(shader_stage),
                                              shader_info.entry_point.value(), *shader_info.expected_push_layout);
            if (metadata.layout.push_layout != expected)
                return layout_mismatch(debug_name_opt, expected, metadata.layout.push_layout);
            return {};
        };
        tl_last_spirv_from_cache = false;
        std::vector<u32> spirv = {};
        {
            ShaderCode code;
            if (auto const * shader_source = std::get_if<ShaderFile>(&shader_info.source))
            {
                if (shader_source->path.extension() != ".slang")
                {
                    return Result<std::vector<u32>>("Only .slang shader files are supported: " + shader_source->path.string());
                }
                auto ret = [this, &shader_source]() -> hatsune::Result<std::filesystem::path>
                {
                    if (this->virtual_files.contains(shader_source->path.string()))
                    {
                        return hatsune::Result<std::filesystem::path>(shader_source->path);
                    }
                    else
                    {
                        return full_path_to_file(shader_source->path);
                    }
                }();
                if (ret.is_err())
                {
                    return Result<std::vector<u32>>(ret.message());
                }
                // A failed first compile can still be repaired and reloaded from this file.
                metadata.dependencies.emplace(ret.value(), std::chrono::file_clock::now());
                // Let Slang resolve nested includes and report the files for hot reload.
                code.string = "#include \"" + ret.value().generic_string() + "\"\n";
            }
            else if (auto const * source = std::get_if<ShaderCode>(&shader_info.source))
            {
                code = *source;
            }
            else
            {
                return Result<std::vector<u32>>(std::string_view{"Missing Slang shader source"});
            }

            uint64_t shader_info_hash = {};
            if (this->info.spirv_cache_folder.has_value())
            {
                shader_info_hash = hash_shader_info(code.string, shader_info, shader_stage, push_data_size);
                StageMetadata cached;
                auto cache_ret = try_load_shader_cache(this->info.spirv_cache_folder.value(), shader_info_hash, cached);
                if (cache_ret.is_ok())
                {
                    metadata = std::move(cached);
                    tl_last_spirv_from_cache = true;
                    if (auto error = validate_layout())
                        return Result<std::vector<u32>>(*error);
                    return cache_ret;
                }
            }
            auto ret = get_spirv_slang(shader_info, shader_stage, push_data_size, code, metadata);

            if (ret.is_err())
            {
                return Result<std::vector<u32>>(ret.message());
            }

            if (auto error = validate_layout())
                return Result<std::vector<u32>>(*error);
            spirv = std::move(ret.value());

            if (this->info.spirv_cache_folder.has_value())
            {
                save_shader_cache(this->info.spirv_cache_folder.value(), shader_info_hash, spirv, metadata);
            }
        }

        std::string name = "unnamed-shader";
        if (!debug_name_opt.empty())
        {
            name = debug_name_opt;
        }
        else if (auto const * shader_file = std::get_if<ShaderFile>(&shader_info.source))
        {
            name = shader_file->path.string();
        }

        if (this->info.write_out_spirv.has_value())
        {
            std::replace(name.begin(), name.end(), '/', '_');
            std::replace(name.begin(), name.end(), '\\', '_');
            std::replace(name.begin(), name.end(), ':', '_');
            name = name + "." + std::string{stage_string(shader_stage)} + "." + shader_info.entry_point.value() + ".spv";
            auto out_folder = this->info.write_out_spirv.value();
            std::filesystem::create_directories(out_folder);
            std::ofstream ofs(out_folder / name, std::ios_base::trunc | std::ios_base::binary);
            ofs.write(r_cast<char const *>(spirv.data()), static_cast<std::streamsize>(spirv.size() * 4));
            ofs.close();

            // std::cout << std::hex;
            // u32 codepoint = 0;
            // for (auto const & i : spirv)
            // {
            //     std::cout << "0x" << std::setw(8) << std::setfill('0') << i << ", ";
            //     ++codepoint;
            //     if ((codepoint & 0x7) == 0)
            //     {
            //         std::cout << "\n";
            //     }
            // }
            // std::cout << std::endl
            //           << std::endl;
        }

        return Result<std::vector<u32>>(spirv);
    }

    auto ImplPipelineManager::full_path_to_file(std::filesystem::path const & path) -> Result<std::filesystem::path>
    {
        if (std::filesystem::exists(path))
        {
            return Result<std::filesystem::path>(std::filesystem::canonical(path));
        }
        for (auto const & root : info.root_paths)
        {
            auto const potential_path = root / path;
            if (std::filesystem::exists(potential_path))
            {
                return Result<std::filesystem::path>(std::filesystem::canonical(potential_path));
            }
        }
        std::string error_msg = {};
        error_msg += "could not find file :\"";
        error_msg += path.string();
        error_msg += "\"";
        return Result<std::filesystem::path>(std::string_view(error_msg));
    }

    // Keep the descriptor, not just a byte count or a hash. getFullName preserves
    // resource ID and pointer target types. Never follow pointers into recursive data.
    static auto describe_push_type(slang::TypeLayoutReflection * layout, std::string const & path, usize offset, std::string & out) -> bool
    {
        using Kind = slang::TypeReflection::Kind;
        constexpr auto uniform = SLANG_PARAMETER_CATEGORY_UNIFORM;
        if (!layout || !layout->getType())
            return false;
        Slang::ComPtr<slang::IBlob> name;
        if (SLANG_FAILED(layout->getType()->getFullName(name.writeRef())) || !name)
            return false;
        out += std::format("\n{}@{}: ", path, offset);
        if (layout->getKind() == Kind::Array)
            out += "array";
        else
            out.append(static_cast<char const *>(name->getBufferPointer()), name->getBufferSize());
        out += std::format("({}B)", layout->getSize(uniform));
        switch (layout->getKind())
        {
        case Kind::Struct:
            for (unsigned i = 0; i < layout->getFieldCount(); ++i)
            {
                auto * field = layout->getFieldByIndex(i);
                if (!field || !field->getName())
                    return false;
                if (!describe_push_type(field->getTypeLayout(), path + "." + field->getName(), offset + field->getOffset(uniform), out))
                    return false;
            }
            break;
        case Kind::Array:
            out += std::format("[{} stride={}]", layout->getElementCount(), layout->getElementStride(uniform));
            return describe_push_type(layout->getElementTypeLayout(), path + "[]", offset, out);
        case Kind::Matrix:
        {
            auto const mode = layout->getMatrixLayoutMode();
            if (mode == SLANG_MATRIX_LAYOUT_MODE_UNKNOWN)
                return false;
            out += std::format("[{}x{} {}]", layout->getRowCount(), layout->getColumnCount(),
                               mode == SLANG_MATRIX_LAYOUT_ROW_MAJOR ? "row_major" : "column_major");
            break;
        }
        default: break; // Fully qualified leaf type and size above.
        }
        return true;
    }

    auto ImplPipelineManager::get_spirv_slang(ShaderCompileInfo const & shader_info, ShaderStage shader_stage, u32 push_data_size, ShaderCode const & code, StageMetadata & metadata) -> Result<std::vector<u32>>
    {
        // IGlobalSession is NOT thread-safe: concurrent compile() calls on sessions derived
        // from a shared global session race on its internal type registry and module cache.
        // Fix: each thread owns an independent IGlobalSession, created lazily on first use.
        static thread_local Slang::ComPtr<slang::IGlobalSession> tl_global_session = {};
        if (!tl_global_session)
        {
            auto ret = slang::createGlobalSession(tl_global_session.writeRef());
            if (SLANG_FAILED(ret))
            {
                return Result<std::vector<u32>>(std::string_view{"Failed to initialize Slang"});
            }
        }

        auto session = Slang::ComPtr<slang::ISession>{};

        {
            auto search_paths_strings = std::vector<std::string>{};
            auto search_paths = std::vector<char const *>{};
            search_paths_strings.reserve(this->info.root_paths.size());
            search_paths.reserve(this->info.root_paths.size());
            for (auto const & path : this->info.root_paths)
            {
                search_paths_strings.push_back(path.string());
                search_paths.push_back(search_paths_strings.back().c_str());
            }

            auto macros = std::vector<slang::PreprocessorMacroDesc>{};
            macros.reserve(shader_info.defines.size());
            for (auto const & [name, value] : shader_info.defines)
            {
                macros.push_back({name.c_str(), value.c_str()});
            }

            auto target_desc = slang::TargetDesc{};
            target_desc.format = SlangCompileTarget::SLANG_SPIRV;
            // tl_global_session is thread-local so no lock is needed here.
            target_desc.profile = tl_global_session->findProfile("spirv_1_6");
            target_desc.flags = SLANG_TARGET_FLAG_GENERATE_SPIRV_DIRECTLY;

            target_desc.forceGLSLScalarBufferLayout = true;

            auto session_desc = slang::SessionDesc{};
            session_desc.targets = &target_desc;
            session_desc.targetCount = 1;
            session_desc.searchPaths = search_paths.data();
            session_desc.searchPathCount = static_cast<SlangInt>(search_paths.size());
            session_desc.preprocessorMacros = macros.data();
            session_desc.preprocessorMacroCount = static_cast<SlangInt>(macros.size());
            session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;

            if (SLANG_FAILED(tl_global_session->createSession(session_desc, session.writeRef())))
            {
                return Result<std::vector<u32>>(std::string_view{"Failed to create Slang compiler session"});
            }
        }

        auto const & name = shader_info.entry_point.value();
        auto error_message_prefix = std::string("SLANG [") + name + "] ";

        Slang::ComPtr<SlangCompileRequest> slangRequest = nullptr;
        if (SLANG_FAILED(session->createCompileRequest(slangRequest.writeRef())) || !slangRequest)
        {
            return Result<std::vector<u32>>(std::string_view{"internal error: session->createCompileRequest(&slangRequest) returned nullptr"});
        }
        std::array<char const *, 4> cmd_args = {
            // https://github.com/shader-slang/slang/issues/3532
            // Disables warning for aliasing bindings.
            // clang-format off
            "-warnings-disable", "39001",
            "-O0",
            "-g2",
            // clang-format on
        };
        slangRequest->processCommandLineArguments(cmd_args.data(), static_cast<int>(cmd_args.size()));

        // Dependencies are recorded with the time from before slang reads them.
        // A file saved while the compile runs then counts as changed and triggers another reload.
        auto const compile_start_time = std::chrono::file_clock::now();
        for (auto const & [virtual_path, virtual_file] : virtual_files)
        {
            int virtualFileIndex = slangRequest->addTranslationUnit(SLANG_SOURCE_LANGUAGE_SLANG, virtual_path.c_str());
            slangRequest->addTranslationUnitSourceString(virtualFileIndex, virtual_path.c_str(), virtual_file.contents.c_str());
            metadata.dependencies.insert({virtual_path, compile_start_time});
        }

        auto const filename = "_hatsune_file";

        int translationUnitIndex = slangRequest->addTranslationUnit(SLANG_SOURCE_LANGUAGE_SLANG, filename);
        slangRequest->addTranslationUnitSourceString(translationUnitIndex, "_hatsune_slang_main", code.string.c_str());

        SlangResult const compileRes = slangRequest->compile();
        auto diagnostics = slangRequest->getDiagnosticOutput();

        // Slang cannot enumerate dependencies on an unsuccessful compile.
        if (SLANG_FAILED(compileRes))
        {
            return Result<std::vector<u32>>(error_message_prefix + diagnostics);
        }
        auto const dependency_n = slangRequest->getDependencyFileCount();
        for (int32_t dependency_i = 0; dependency_i < dependency_n; ++dependency_i)
        {
            auto const * const dep_path = slangRequest->getDependencyFilePath(dependency_i);
            if (std::strcmp(dep_path, "_hatsune_slang_main") != 0)
            {
                metadata.dependencies.insert({dep_path, compile_start_time});
            }
        }

        auto * refl = slangRequest->getReflection();
        i32 entry_point_n = static_cast<i32>(spReflection_getEntryPointCount(refl));
        i32 entry_point_index = -1;
        for (i32 i = 0; i < entry_point_n; ++i)
        {
            auto * entry_refl = spReflection_getEntryPointByIndex(refl, static_cast<u32>(i));
            auto const * entry_name = spReflectionEntryPoint_getName(entry_refl);
            if (strcmp(entry_name, shader_info.entry_point.value().c_str()) == 0)
            {
                if (spReflectionEntryPoint_getStage(entry_refl) != slang_stage(shader_stage))
                {
                    return Result<std::vector<u32>>(error_message_prefix + "Expected stage " + std::string(stage_string(shader_stage)));
                }
                if (shader_stage == ShaderStage::COMP)
                {
                    std::array<SlangUInt, 3> group{};
                    spReflectionEntryPoint_getComputeThreadGroupSize(entry_refl, group.size(), group.data());
                    for (usize axis = 0; axis < group.size(); ++axis)
                    {
                        if (group[axis] == 0 || group[axis] > UINT32_MAX)
                            return Result<std::vector<u32>>(error_message_prefix + "Invalid Slang thread group size");
                        metadata.layout.thread_group_size[axis] = static_cast<u32>(group[axis]);
                    }
                }
                entry_point_index = i;
                break;
            }
        }
        if (entry_point_index == -1)
        {
            return Result<std::vector<u32>>(error_message_prefix + "Failed to find entry point '" + shader_info.entry_point.value() + "' in module");
        }

        metadata.layout.push_layout = std::format("{} {}", shader_stage_abbrev(shader_stage), name);
        bool found_push_data = false;
        for (unsigned i = 0; i < spReflection_GetParameterCount(refl); ++i)
        {
            auto * parameter = spReflection_GetParameterByIndex(refl, i);
            auto * layout = spReflectionVariableLayout_GetTypeLayout(parameter);
            if (spReflectionTypeLayout_GetParameterCategory(layout) != SLANG_PARAMETER_CATEGORY_PUSH_CONSTANT_BUFFER)
                continue;
            if (found_push_data)
                return Result<std::vector<u32>>(error_message_prefix + "Expected at most one push-data block");
            found_push_data = true;
            auto * element = spReflectionTypeLayout_GetElementTypeLayout(layout);
            if (!element)
                return Result<std::vector<u32>>(error_message_prefix + "Missing push-data layout");
            auto const size = spReflectionTypeLayout_GetSize(element, SLANG_PARAMETER_CATEGORY_UNIFORM);
            if (size > push_data_size)
                return Result<std::vector<u32>>(error_message_prefix + std::format("Slang push data requires {} bytes, declared {}", size, push_data_size));
            if (!describe_push_type(reinterpret_cast<slang::TypeLayoutReflection *>(element), "Params", 0, metadata.layout.push_layout))
                return Result<std::vector<u32>>(error_message_prefix + "Incomplete Slang push-data reflection");
        }

        auto spirv_code = Slang::ComPtr<slang::IBlob>{};
        {
            auto result = slangRequest->getEntryPointCodeBlob(entry_point_index, 0, spirv_code.writeRef());
            if (result != 0)
            {
                return Result<std::vector<u32>>(error_message_prefix + slangRequest->getDiagnosticOutput());
            }
        }

        auto result_span = std::span<u32 const>{static_cast<u32 const *>(spirv_code->getBufferPointer()), spirv_code->getBufferSize() / sizeof(u32)};
        auto result = std::vector<u32>{};
        result.insert(result.begin(), result_span.begin(), result_span.end());

        return Result<std::vector<u32>>(result);
    }

    auto ImplPipelineManager::zero_ref_callback(ImplHandle const * handle)
    {
        auto const * self = static_cast<ImplPipelineManager const *>(handle);
        delete self;
    }

} // namespace hatsune

template struct hatsune::ManagedPtr<hatsune::ImplPipelineManager>;
