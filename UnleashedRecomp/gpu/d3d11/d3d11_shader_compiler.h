//
// d3d11_shader_compiler.h
//
// Runtime shader compilation support for the experimental D3D11 backend.
//
// The renderer's HLSL (both the built-in post shaders and the recompiled guest
// shaders) targets Shader Model 6 / DXC conventions: register spaces, unbounded
// descriptor heap arrays, [[vk::push_constant]] attributes and a linkable
// g_SpecConstants() specialization function. None of that exists on D3D11, so
// this compiler replaces those DirectX 12 / SM6 exclusive features:
//
//  - register(tN, spaceM) is flattened into the D3D11 register window layout
//    (texture spaces map to t(M * 16) + N, other spaces are dropped).
//  - Unbounded descriptor heap arrays (g_Texture2DDescriptorHeap[] etc.) are
//    bounded to the 16 slots the backend binds per window.
//  - [[vk::push_constant]] is stripped; the buffers keep their fixed registers.
//  - The g_SpecConstants() library function (baked on D3D12 with the DXC
//    linker) is replaced with a constant define carrying the requested
//    specialization constant bits.
//
// The output is compiled to Shader Model 5.0 DXBC with D3DCompile, which the
// D3D11 backend consumes directly.
//

#pragma once

#if defined(_WIN32)

#include <d3dcommon.h>
#include <wrl/client.h>

#include <functional>
#include <string>

namespace plume
{
    // Lookups resolve #include directives against embedded shader sources.
    // Returns true and fills outSource when the include is known.
    using D3D11ShaderIncludeLookup = std::function<bool(const char *name, std::string &outSource)>;

    // Registers an embedded .hlsli include so D3D11PreprocessHlsl can expand it.
    void D3D11RegisterShaderInclude(const char *name, const void *data, size_t size);

    // Resolves all registered includes (used as the default lookup).
    bool D3D11LookupShaderInclude(const char *name, std::string &outSource);

    // Expands #include directives and rewrites the SM6/DXC specific constructs
    // into Shader Model 5.0 compatible HLSL. specConstants is baked into
    // g_SpecConstants(). Pass 0 when the shader does not use spec constants.
    std::string D3D11PreprocessHlsl(const void *source, size_t size, uint32_t specConstants,
        const D3D11ShaderIncludeLookup &lookup = D3D11LookupShaderInclude);

    // Compiles preprocessed HLSL to DXBC for the given profile ("vs_5_0", "ps_5_0", "cs_5_0").
    bool D3D11CompileHlsl(const std::string &source, const char *entryPointName, const char *profile,
        Microsoft::WRL::ComPtr<ID3DBlob> &outBlob, std::string *outErrors = nullptr);

    // Convenience: preprocess + compile in one call.
    bool D3D11CompileShader(const void *source, size_t size, const char *entryPointName, const char *profile,
        uint32_t specConstants, Microsoft::WRL::ComPtr<ID3DBlob> &outBlob, std::string *outErrors = nullptr);
}

#endif // _WIN32
