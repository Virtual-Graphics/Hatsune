#pragma once

#include <hatsune/gpu_resources.hpp>
#include <hatsune/core.hpp>
#include <hatsune/types.hpp>
#include <span>

namespace hatsune
{
    struct ImplComputePipeline;
    struct ImplRasterPipeline;
    struct ImplRayTracingPipeline;
    struct ImplRayTracingPipelineLibrary;

    struct ShaderCreateFlagsProperties
    {
        using Data = u32;
    };
    using ShaderCreateFlags = Flags<ShaderCreateFlagsProperties>;
    struct ShaderCreateFlagBits
    {
        static inline constexpr ShaderCreateFlags NONE = {0x00000000};
        static inline constexpr ShaderCreateFlags ALLOW_VARYING_SUBGROUP_SIZE  = {0x00000001};
        static inline constexpr ShaderCreateFlags REQUIRE_FULL_SUBGROUPS  = {0x00000002};
    };

    struct ShaderInfo
    {
        u32 const * byte_code = {};
        u32 byte_code_size = {};
        ShaderCreateFlags create_flags = {};
        Optional<u32> required_subgroup_size = {};
        SmallString entry_point = "main";
    };

    // TODO: find a better way to link shader groups to shaders than by index
    struct RayTracingShaderGroupInfo
    {
        ShaderGroup type;
        u32 general_shader_index = (~0U);
        u32 closest_hit_shader_index = (~0U);
        u32 any_hit_shader_index = (~0U);
        u32 intersection_shader_index = (~0U);
    };

    struct StridedDeviceAddressRegion
    {
        DeviceAddress address {};
        u64 stride {};
        u64 size {};
    };

    struct RayTracingShaderBindingTable
    {
        // Each region describes all available records. trace_rays selects exactly one raygen.
        StridedDeviceAddressRegion raygen_region = {};
        StridedDeviceAddressRegion miss_region = {};
        StridedDeviceAddressRegion hit_region = {};
        StridedDeviceAddressRegion callable_region = {};
        // Set by create_default_sbt(). Zero leaves custom table compatibility to the caller.
        u64 source_pipeline_id = {};
    };

    struct RayTracingPipelineInfo
    {
        std::span<ShaderInfo const> ray_gen_shaders = {};
        std::span<ShaderInfo const> intersection_shaders = {};
        std::span<ShaderInfo const> any_hit_shaders = {};
        std::span<ShaderInfo const> callable_shaders = {};
        std::span<ShaderInfo const> closest_hit_shaders = {};
        std::span<ShaderInfo const> miss_hit_shaders = {};
        std::span<RayTracingShaderGroupInfo const> shader_groups = {};
        std::span<struct RayTracingPipelineLibrary const> pipeline_libraries = {};
        u32 max_ray_recursion_depth = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        SmallString name = {};
    };

    /**
     * @brief   Represents a pipeline state object, usable in recording commands.
     *
     * THREADSAFETY:
     * * is internally synchronized
     * * may be passed to different threads
     * * may be used by multiple threads at the same time.
     */
    struct DAXA_EXPORT_CXX RayTracingPipeline final : ManagedPtr<RayTracingPipeline, ImplRayTracingPipeline *>
    {
        RayTracingPipeline() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        /// The pipeline owns its metadata. Shader byte_code is not retained after creation.
        [[nodiscard]] auto info() const -> RayTracingPipelineInfo const &;

        struct SbtPair { hatsune::BufferId buffer; RayTracingShaderBindingTable table; };
        [[nodiscard]] auto create_default_sbt() const -> SbtPair;
        /// Tests the origin of a generated SBT, not whether the caller still owns its buffer.
        /// A successful hot reload replaces the pipeline and requires a new table.
        [[nodiscard]] auto is_sbt_current(RayTracingShaderBindingTable const & table) const -> bool;
        void get_shader_group_handles(void *out_blob, uint32_t first_group = 0, int32_t group_count = -1) const;

      protected:
        friend struct Device;
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct DAXA_EXPORT_CXX RayTracingPipelineLibrary final : ManagedPtr<RayTracingPipelineLibrary, ImplRayTracingPipelineLibrary *>
    {
        RayTracingPipelineLibrary() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// @return reference to info of object.
        /// The pipeline owns its metadata. Shader byte_code is not retained after creation.
        [[nodiscard]] auto info() const -> RayTracingPipelineInfo const &;

        void get_shader_group_handles(void *out_blob, uint32_t first_group = 0, int32_t group_count = -1) const;

      protected:
        friend struct Device;
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct ComputePipelineInfo
    {
        ShaderInfo shader_info = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        SmallString name = {};
    };

    /**
     * @brief   Represents a pipeline state object, usable in recording commands.
     *
     * THREADSAFETY:
     * * is internally synchronized
     * * may be passed to different threads
     * * may be used by multiple threads at the same time.
     */
    struct DAXA_EXPORT_CXX ComputePipeline final : ManagedPtr<ComputePipeline, ImplComputePipeline *>
    {
        ComputePipeline() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// The pipeline owns its metadata. Shader byte_code is not retained after creation.
        [[nodiscard]] auto info() const -> ComputePipelineInfo const &;

      protected:
        friend struct Device;
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };

    struct DepthTestInfo
    {
        Format depth_attachment_format = Format::UNDEFINED;
        bool enable_depth_write = {};
        CompareOp depth_test_compare_op = CompareOp::LESS_OR_EQUAL;
        f32 min_depth_bounds = 0.0f;
        f32 max_depth_bounds = 1.0f;
    };

    struct ConservativeRasterInfo
    {
        ConservativeRasterizationMode mode = {};
        float size = {};
    };

    struct LineRasterInfo
    {
        LineRasterizationMode mode = {};
        bool stippled = {};
        uint32_t stipple_factor = {};
        uint16_t stipple_pattern = {};
    };

    enum struct RasterizationSamples : u32
    {
        E1 = 0x00000001,
        E2 = 0x00000002,
        E4 = 0x00000004,
        E8 = 0x00000008,
    };

    struct RasterizerInfo
    {
        PrimitiveTopology primitive_topology = PrimitiveTopology::TRIANGLE_LIST;
        bool primitive_restart_enable = {};
        PolygonMode polygon_mode = PolygonMode::FILL;
        FaceCullFlags face_culling = FaceCullFlagBits::NONE;
        FrontFaceWinding front_face_winding = FrontFaceWinding::CLOCKWISE;
        bool depth_clamp_enable = {};
        bool rasterizer_discard_enable = {};
        bool depth_bias_enable = {};
        f32 depth_bias_constant_factor = 0.0f;
        f32 depth_bias_clamp = 0.0f;
        f32 depth_bias_slope_factor = 0.0f;
        f32 line_width = 1.0f;
        Optional<ConservativeRasterInfo> conservative_raster_info = {};
        Optional<LineRasterInfo> line_raster_info = {};
        // When left as none, the pipeline will use the current msaa value of the command recorder.
        Optional<RasterizationSamples> static_state_sample_count = {};
    };

    struct RenderAttachment
    {
        Format format = {};
        Optional<BlendInfo> blend = {};
    };

    struct TesselationInfo
    {
        u32 control_points = 3;
        TesselationDomainOrigin origin = {};
    };

    struct RasterPipelineInfo
    {
        Optional<ShaderInfo> mesh_shader_info = {};
        Optional<ShaderInfo> vertex_shader_info = {};
        Optional<ShaderInfo> tesselation_control_shader_info = {};
        Optional<ShaderInfo> tesselation_evaluation_shader_info = {};
        Optional<ShaderInfo> fragment_shader_info = {};
        Optional<ShaderInfo> task_shader_info = {};
        FixedList<RenderAttachment, 8> color_attachments = {};
        Optional<DepthTestInfo> depth_test = {};
        Optional<TesselationInfo> tesselation = {};
        RasterizerInfo raster = {};
        u32 push_data_size = hatsune::MAX_PUSH_DATA_SIZE;
        SmallString name = {};
    };

    /**
     * @brief   Represents a pipeline state object, usable in recording commands.
     *
     * THREADSAFETY:
     * * is internally synchronized
     * * may be passed to different threads
     * * may be used by multiple threads at the same time.
     */
    struct DAXA_EXPORT_CXX RasterPipeline final : ManagedPtr<RasterPipeline, ImplRasterPipeline *>
    {
        RasterPipeline() = default;

        /// THREADSAFETY:
        /// * reference MUST NOT be read after the object is destroyed.
        /// The pipeline owns its metadata. Shader byte_code is not retained after creation.
        [[nodiscard]] auto info() const -> RasterPipelineInfo const &;

      protected:
        friend struct Device;
        template <typename T, typename H_T>
        friend struct ManagedPtr;
        static auto inc_refcnt(ImplHandle const * object) -> u64;
        static auto dec_refcnt(ImplHandle const * object) -> u64;
    };
} // namespace hatsune
