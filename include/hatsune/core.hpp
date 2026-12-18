#pragma once

#include <cstdint>

#define DAXA_EXPORT_CXX
namespace hatsune { inline constexpr std::uint32_t MAX_PUSH_DATA_SIZE = 256; }
inline constexpr int DAXA_SMALL_STRING_CAPACITY = 63;

// Opaque backend storage, never exposed as a C API.
struct daxa_ImplDevice;
struct daxa_ImplCommandRecorder;
struct daxa_ImplExecutableCommandList;
struct daxa_ImplInstance;
struct daxa_ImplRayTracingPipeline;
struct daxa_ImplRayTracingPipelineLibrary;
struct daxa_ImplComputePipeline;
struct daxa_ImplRasterPipeline;
struct daxa_ImplSwapchain;
struct daxa_ImplBinarySemaphore;
struct daxa_ImplTimelineSemaphore;
struct daxa_ImplEvent;
struct daxa_ImplTimelineQueryPool;
struct daxa_ImplMemoryBlock;

#include <optional>
#include <string>

#if !defined(DAXA_VALIDATION)
#if defined(NDEBUG) && !defined(RELWITHDEBINFO)
#define DAXA_VALIDATION 0
#else
#define DAXA_VALIDATION 1
#endif
#endif

#if DAXA_VALIDATION
#include <iostream>
#include <stdexcept>

#define DAXA_GPU_ID_VALIDATION 1

#define DAXA_DBG_ASSERT_FAIL_STRING "[[HATSUNE ASSERT FAILURE]]"

#define DAXA_DBG_ASSERT_TRUE_M(x, m)                                              \
    do                                                                            \
    {                                                                             \
        if (std::is_constant_evaluated())                                         \
        {                                                                         \
            /* how do we check this??? static_assert(x); */                       \
        }                                                                         \
        else if (!(x))                                                            \
        {                                                                         \
            std::cerr << DAXA_DBG_ASSERT_FAIL_STRING << ": " << (m) << std::endl; \
            std::abort();                                                         \
        }                                                                         \
    } while (false)
#else

#define DAXA_DBG_ASSERT_TRUE_M(x, m)

#endif

#if !defined(DAXA_GPU_ID_VALIDATION)
#define DAXA_GPU_ID_VALIDATION 0
#endif

#if !defined(DAXA_REMOVE_DEPRECATED)
#define DAXA_REMOVE_DEPRECATED 1
#endif

namespace hatsune
{
    template <typename T>
    struct Result
    {
        std::optional<T> v = {};
        std::string m = {};

        explicit Result(T && value)
            : v{std::move(value)}, m{""}
        {
        }

        explicit Result(T const & value)
            : v{value}, m{""}
        {
        }

        explicit Result(std::optional<T> && opt)
            : v{std::move(opt)}, m{opt.has_value() ? "" : "default error message"}
        {
        }

        explicit Result(std::optional<T> const & opt)
            : v{opt}, m{opt.has_value() ? "" : "default error message"}
        {
        }

        explicit Result(std::string_view message)
            : v{std::nullopt}, m{message}
        {
        }

        bool is_ok() const
        {
            return v.has_value();
        }

        bool is_err() const
        {
            return !v.has_value();
        }

        auto value() const -> T const &
        {
            return v.value();
        }

        auto value() -> T &
        {
            DAXA_DBG_ASSERT_TRUE_M(v.has_value(), (m != "" ? m : "tried getting value of empty Result"));
            return v.value();
        }

        auto message() const -> std::string const &
        {
            return m;
        }

        auto to_string() const -> std::string
        {
            if (v.has_value())
            {
                return "Result OK";
            }
            else
            {
                return std::string("Result Err: ") + m;
            }
        }

        operator bool() const
        {
            return v.has_value();
        }

        auto operator!() const -> bool
        {
            return !v.has_value();
        }
    };

    template <>
    struct Result<void>
    {
        bool v = {};
        std::string m = {};

        explicit Result(bool opt)
            : v{opt}, m{opt ? "" : "default error message"}
        {
        }

        explicit Result(std::string_view message)
            : v{false}, m{message}
        {
        }

        bool is_ok() const
        {
            return v;
        }

        bool is_err() const
        {
            return !v;
        }

        auto message() const -> std::string const &
        {
            return m;
        }

        auto to_string() const -> std::string
        {
            if (v)
            {
                return "Result OK";
            }
            else
            {
                return std::string("Result Err: ") + m;
            }
        }

        operator bool() const
        {
            return v;
        }

        auto operator!() const -> bool
        {
            return !v;
        }
    };
} // namespace hatsune
