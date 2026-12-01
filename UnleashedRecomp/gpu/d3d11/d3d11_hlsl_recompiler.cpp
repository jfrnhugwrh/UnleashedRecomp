//
// d3d11_hlsl_recompiler.cpp
//
// See d3d11_hlsl_recompiler.h for the overview. This file only bridges the game
// to XenosRecomp's ShaderRecompiler; all of the actual translation happens in
// tools/XenosRecomp/XenosRecomp/shader_recompiler.cpp, which is compiled into
// this target so the runtime generator stays identical to the offline one.
//

#if defined(_WIN32) && defined(UNLEASHED_RECOMP_D3D11)

// Must come first: it supplies fmt and the be<T> wrapper that XenosRecomp's
// headers expect in place of the tool's precompiled header.
#include "d3d11_hlsl_recompiler_support.h"

#include "d3d11_hlsl_recompiler.h"

// The recompiler reads the guest big-endian structures through its own
// declarations; shader_recompiler.h pulls in shader.h/shader_code.h, which are
// shared with the offline tool.
#include "shader_recompiler.h"

#include <cstring>

namespace plume
{
    // Matches the check XenosRecomp's main.cpp uses when scanning shader
    // archives: the top 24 bits of the container flags are the D3D shader
    // container magic.
    static constexpr uint32_t GuestShaderContainerMask = 0xFFFFFF00;
    static constexpr uint32_t GuestShaderContainerMagic = 0x102A1100;

    bool D3D11IsGuestShaderContainer(const void *data, size_t size)
    {
        if (data == nullptr || size < sizeof(ShaderContainer))
            return false;

        uint32_t flags = 0;
        memcpy(&flags, data, sizeof(flags));

        // The guest data is big-endian, so the magic appears byte-reversed when
        // read directly unless the compiler is big-endian.
        uint32_t bigEndianFlags = d3d11recomp::ByteSwap(flags);

        return (bigEndianFlags & GuestShaderContainerMask) == GuestShaderContainerMagic;
    }

    std::string D3D11GenerateGuestShaderHlsl(const void *data, size_t size, std::string_view include,
        bool *isPixelShader)
    {
        if (isPixelShader != nullptr)
            *isPixelShader = false;

        if (!D3D11IsGuestShaderContainer(data, size))
            return {};

        // The container has to be large enough for the header the recompiler
        // reads before it can trust the offsets inside it.
        if (size < sizeof(ShaderContainer))
            return {};

        const auto *container = static_cast<const ShaderContainer *>(data);
        size_t payloadEnd = size_t(container->shaderOffset) + sizeof(Shader);
        if (payloadEnd > size)
            return {};

        // recompile() expects the shader data to start with the container and a
        // populated constant table; both are validated here so a malformed
        // shader cannot walk off the end of guest memory.
        if (size_t(container->constantTableOffset) >= size)
            return {};

        // The recompiler prepends this include text to the generated source.
        // The game embeds shader_common.h (see the BIN2C call in CMakeLists), so
        // the runtime path uses the exact same prelude as the offline tool.
        if (include.empty())
            return {};

        ShaderRecompiler recompiler;
        recompiler.recompile(static_cast<const uint8_t *>(data), include);

        if (isPixelShader != nullptr)
            *isPixelShader = recompiler.isPixelShader;

        return std::move(recompiler.out);
    }
}

#endif // _WIN32 && UNLEASHED_RECOMP_D3D11
