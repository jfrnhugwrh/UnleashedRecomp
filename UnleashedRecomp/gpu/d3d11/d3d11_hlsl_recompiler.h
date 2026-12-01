//
// d3d11_hlsl_recompiler.h
//
// Runtime guest-shader HLSL generation for the experimental D3D11 backend.
//
// The renderer's shader caches are DXIL (D3D12) and SPIR-V (Vulkan); D3D11
// needs Shader Model 5.0 source instead. XenosRecomp normally emits that HLSL
// offline, but the switch to do so is not implemented there, and the compiled
// game still receives the original guest shader container in guest memory when
// the game registers a shader. So the HLSL is regenerated on demand with the
// very same recompiler the offline tool uses (shader_recompiler.cpp is
// compiled into this target), and handed to D3DCompile.
//
// This removes the need for an HLSL cache: no cache symbols, no custom
// XenosRecomp build, and shaders the offline tool never saw still work.
//

#pragma once

#if defined(_WIN32) && defined(UNLEASHED_RECOMP_D3D11)

#include <cstdint>
#include <string>
#include <string_view>

namespace plume
{
    // Returns true if the bytes look like a guest shader container
    // (XenosRecomp's 0x102A11XX magic, matching the offline tool's check).
    bool D3D11IsGuestShaderContainer(const void *data, size_t size);

    // Regenerates Shader Model 5.0 HLSL for the guest shader bytes at data.
    //
    // include is the shader_common.h prelude the recompiler prepends to every
    // shader; video.cpp passes the copy embedded in the executable so the
    // runtime path matches the offline generator exactly.
    //
    // Returns an empty string when the bytes are not a guest shader container,
    // when the container is malformed, or when the shader could not be
    // translated.
    std::string D3D11GenerateGuestShaderHlsl(const void *data, size_t size, std::string_view include,
        bool *isPixelShader = nullptr);
}

#endif // _WIN32 && UNLEASHED_RECOMP_D3D11
