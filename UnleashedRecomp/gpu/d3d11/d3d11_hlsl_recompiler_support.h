//
// d3d11_hlsl_recompiler_support.h
//
// Force-included support header for building XenosRecomp's ShaderRecompiler
// inside the game.
//
// The D3D11 backend cannot consume the DXIL/SPIR-V shader caches that the
// offline XenosRecomp tool bakes, so guest shaders are regenerated as HLSL at
// runtime instead, from the same guest shader container bytes. To avoid
// maintaining a fork of the generator, the app compiles upstream's
// tools/XenosRecomp/XenosRecomp/shader_recompiler.cpp directly; this header
// supplies the two things that translation unit expects from XenosRecomp's
// precompiled header (fmt and the big-endian be<T> wrapper) without pulling in
// dxcapi.h, xxhash or zstd.
//
// It is injected with /FI (MSVC, clang-cl) or -include (GCC/Clang) and marked
// SKIP_PRECOMPILE_HEADERS, so the game's own stdafx.h stays out of the way.
//

#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <fmt/core.h>

// XenosRecomp uses XENOS_RECOMP to enable the UnleashedRecomp-specific shader
// behaviour (reverse-Z projection, meta instancing, alpha-to-coverage). The
// caches shipped by the original tool were built with it, so the runtime
// generator has to agree with them or the generated HLSL will not match the
// pipeline state the game sets up.
#ifndef UNLEASHED_RECOMP
#define UNLEASHED_RECOMP
#endif

namespace d3d11recomp
{
    template<typename T>
    static T ByteSwap(T value)
    {
        if constexpr (sizeof(T) == 1)
            return value;
        else if constexpr (sizeof(T) == 2)
            return static_cast<T>(__builtin_bswap16(static_cast<uint16_t>(value)));
        else if constexpr (sizeof(T) == 4)
            return static_cast<T>(__builtin_bswap32(static_cast<uint32_t>(value)));
        else if constexpr (sizeof(T) == 8)
            return static_cast<T>(__builtin_bswap64(static_cast<uint64_t>(value)));

        static_assert(sizeof(T) <= 8, "Unexpected byte size.");
        return value;
    }
}

// Mirrors the be<T> helper from XenosRecomp's pch.h: the guest data is
// big-endian PowerPC, the host is little-endian.
template<typename T>
struct be
{
    T value;

    T get() const
    {
        if constexpr (std::is_enum_v<T>)
            return T(d3d11recomp::ByteSwap(std::underlying_type_t<T>(value)));
        else
            return d3d11recomp::ByteSwap(value);
    }

    operator T() const
    {
        return get();
    }
};
