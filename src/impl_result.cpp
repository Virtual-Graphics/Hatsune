#include "impl_result.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace hatsune
{
    void check_result(BackendResult result, char const * message, std::initializer_list<BackendResult> allowed)
    {
        if (std::find(allowed.begin(), allowed.end(), result) != allowed.end())
            return;
        std::fprintf(stderr, "Hatsune: %s (result %d)\n", message, static_cast<int>(result));
        std::abort();
    }
} // namespace hatsune
