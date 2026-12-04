#pragma once

#if defined(_WIN32) || defined(__CYGWIN__)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
#endif

#include <cstdint>
#include <cstddef>

#if defined(_WIN32) || defined(__CYGWIN__)
    #if defined(LUMA_PHYSICS_EXPORT)
        #define LUMA_API __declspec(dllexport)
    #elif defined(LUMA_PHYSICS_IMPORT)
        #define LUMA_API __declspec(dllimport)
    #else
        #define LUMA_API
    #endif
#else
    #if defined(__GNUC__) && __GNUC__ >= 4
        #define LUMA_API __attribute__((visibility("default")))
    #else
        #define LUMA_API
    #endif
#endif

namespace Luma::CRXSH {

using Real = float;

constexpr Real DefaultFixedDeltaTime = Real(1.0) / Real(60.0);

} // namespace Luma::CRXSH
