#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>

namespace hatsune
{
    inline constexpr std::uint32_t MAX_PUSH_DATA_SIZE = 256;
    inline constexpr int SMALL_STRING_CAPACITY = 63;

    struct ImplDevice;
    struct ImplCommandRecorder;
    struct ImplExecutableCommandList;
    struct ImplInstance;
    struct ImplSwapchain;
    struct ImplBinarySemaphore;
    struct ImplTimelineSemaphore;
    struct ImplEvent;
    struct ImplTimelineQueryPool;
    struct ImplMemoryBlock;
}

#if !defined(HATSUNE_VALIDATION)
#if defined(NDEBUG) && !defined(RELWITHDEBINFO)
#define HATSUNE_VALIDATION 0
#else
#define HATSUNE_VALIDATION 1
#endif
#endif

#if HATSUNE_VALIDATION
#include <cstdlib>
#include <iostream>

#define HATSUNE_ASSERT(x, message)                                                     \
    do                                                                                 \
    {                                                                                  \
        if (!std::is_constant_evaluated() && !(x))                                     \
        {                                                                              \
            std::cerr << "[[HATSUNE ASSERT FAILURE]]: " << (message) << std::endl;     \
            std::abort();                                                              \
        }                                                                              \
    } while (false)
#else
#define HATSUNE_ASSERT(x, message) ((void)0)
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
            HATSUNE_ASSERT(v.has_value(), (m != "" ? m : "tried getting value of empty Result"));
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
