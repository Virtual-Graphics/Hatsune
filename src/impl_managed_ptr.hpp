#pragma once

#include "impl_core.hpp"

namespace hatsune
{
    template <typename Impl>
    void ManagedPtr<Impl>::retain(Impl * handle)
    {
        handle->inc_refcnt();
    }

    template <typename Impl>
    void ManagedPtr<Impl>::release(Impl * handle)
    {
        // Graph and compiler objects own ordinary C++ handles instead of device child references.
        ImplInstance const * instance = nullptr;
        if constexpr (std::same_as<Impl, ImplInstance>)
            instance = handle;
        else if constexpr (std::same_as<Impl, ImplDevice>)
            instance = handle->instance;
        else if constexpr (requires { handle->device; })
            instance = handle->device->instance;
        handle->dec_refcnt(Impl::zero_ref_callback, instance);
    }
} // namespace hatsune
