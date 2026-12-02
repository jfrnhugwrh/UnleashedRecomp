//
// d3d11_shader_compiler.cpp
//
// See d3d11_shader_compiler.h for an overview of the feature replacements.
//

#if defined(_WIN32) || defined(UNLEASHED_RECOMP_D3D11_PREPROCESS_HOST_TEST)

#if defined(_WIN32)
#include "d3d11_shader_compiler.h"
#include <d3dcompiler.h>
#else
#include <cstdint>
#include <functional>
#include <string>
namespace plume
{
    using D3D11ShaderIncludeLookup = std::function<bool(const char *name, std::string &outSource)>;
    void D3D11RegisterShaderInclude(const char *name, const void *data, size_t size);
    bool D3D11LookupShaderInclude(const char *name, std::string &outSource);
    std::string D3D11PreprocessHlsl(const void *source, size_t size, uint32_t specConstants,
        const D3D11ShaderIncludeLookup &lookup = D3D11LookupShaderInclude);
}
#endif

#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace plume
{
    static std::mutex g_includeMutex;
    static std::unordered_map<std::string, std::string> g_includes;

    void D3D11RegisterShaderInclude(const char *name, const void *data, size_t size)
    {
        std::lock_guard lock(g_includeMutex);
        g_includes[name] = std::string(reinterpret_cast<const char *>(data), size);
    }

    bool D3D11LookupShaderInclude(const char *name, std::string &outSource)
    {
        std::lock_guard lock(g_includeMutex);
        auto findResult = g_includes.find(name);
        if (findResult == g_includes.end())
            return false;

        outSource = findResult->second;
        return true;
    }

    static std::string_view TrimView(std::string_view sv)
    {
        size_t first = sv.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos)
            return {};
        size_t last = sv.find_last_not_of(" \t\r\n");
        return sv.substr(first, last - first + 1);
    }

    static void ExpandIncludes(const std::string &source, const D3D11ShaderIncludeLookup &lookup,
        std::unordered_set<std::string> &expandedIncludes, std::string &out)
    {
        size_t lineStart = 0;

        while (lineStart < source.size())
        {
            size_t lineEnd = source.find('\n', lineStart);
            if (lineEnd == std::string::npos)
                lineEnd = source.size();

            std::string_view line(source.data() + lineStart, lineEnd - lineStart);
            std::string_view directive = TrimView(line);

            // Strip #pragma once so FXC does not emit unknown-pragma warnings.
            if (directive.starts_with("#pragma"))
            {
                std::string_view rest = TrimView(directive.substr(strlen("#pragma")));
                if (rest == "once" || rest.starts_with("once ") || rest.starts_with("once\t") || rest.starts_with("once/"))
                {
                    lineStart = lineEnd + 1;
                    continue;
                }
            }

            if (directive.starts_with("#include"))
            {
                size_t quoteStart = directive.find('"');
                size_t quoteEnd = (quoteStart == std::string_view::npos) ? std::string_view::npos : directive.find('"', quoteStart + 1);

                if (quoteStart != std::string_view::npos && quoteEnd != std::string_view::npos)
                {
                    std::string includeName(directive.substr(quoteStart + 1, quoteEnd - quoteStart - 1));

                    // #pragma once semantics; the renderer headers use this.
                    if (expandedIncludes.insert(includeName).second)
                    {
                        std::string includeSource;
                        if (lookup(includeName.c_str(), includeSource))
                        {
                            ExpandIncludes(includeSource, lookup, expandedIncludes, out);
                        }
                        else
                        {
                            out += "#error Missing D3D11 shader include: ";
                            out += includeName;
                            out += "\n";
                        }
                    }

                    lineStart = lineEnd + 1;
                    continue;
                }
            }

            out.append(line.data(), line.size());
            out += '\n';
            lineStart = lineEnd + 1;
        }
    }

    // Strips all C++11/Vulkan-style [[...]] attributes (such as [[vk::location(N)]],
    // [[vk::push_constant]], [[vk::constant_id(0)]]) which FXC rejects.
    static void StripBracketAttributes(std::string &source)
    {
        size_t searchOffset = 0;
        while ((searchOffset = source.find("[[", searchOffset)) != std::string::npos)
        {
            size_t closePos = source.find("]]", searchOffset + 2);
            if (closePos == std::string::npos)
                break;

            size_t eraseEnd = closePos + 2;
            while (eraseEnd < source.size() && (source[eraseEnd] == ' ' || source[eraseEnd] == '\t'))
                eraseEnd++;

            source.erase(searchOffset, eraseEnd - searchOffset);
        }
    }

    // Rewrites "register(xN, spaceM)" declarations:
    //  - texture (t) and unordered access (u) registers are offset by the
    //    space so each descriptor heap space lands in its own D3D11 register
    //    window (t0/t16/t32);
    //  - constant buffer (b) and sampler (s) spaces are flattened away.
    static void FlattenRegisterSpaces(std::string &source)
    {
        constexpr const char *token = "register(";
        size_t searchOffset = 0;

        while ((searchOffset = source.find(token, searchOffset)) != std::string::npos)
        {
            size_t registerStart = searchOffset + strlen(token);
            size_t closeParen = source.find(')', registerStart);
            if (closeParen == std::string::npos)
                break;

            std::string_view args(source.data() + registerStart, closeParen - registerStart);

            char bank = 0;
            uint32_t registerIndex = 0;
            uint32_t spaceIndex = 0;

            size_t i = 0;
            while (i < args.size() && isspace(static_cast<unsigned char>(args[i])))
                i++;

            if (i < args.size() && isalpha(static_cast<unsigned char>(args[i])))
                bank = static_cast<char>(tolower(static_cast<unsigned char>(args[i++])));

            while (i < args.size() && isdigit(static_cast<unsigned char>(args[i])))
                registerIndex = registerIndex * 10 + static_cast<uint32_t>(args[i++] - '0');

            while (i < args.size() && isspace(static_cast<unsigned char>(args[i])))
                i++;

            if (i < args.size() && args[i] == ',')
            {
                i++;
                while (i < args.size() && isspace(static_cast<unsigned char>(args[i])))
                    i++;

                if (args.substr(i, 5) == "space")
                {
                    i += 5;
                    while (i < args.size() && isdigit(static_cast<unsigned char>(args[i])))
                        spaceIndex = spaceIndex * 10 + static_cast<uint32_t>(args[i++] - '0');
                }
            }

            if (bank == 't' || bank == 'u')
                registerIndex += spaceIndex * 16;

            char replacement[32];
            snprintf(replacement, sizeof(replacement), "register(%c%u)", bank != 0 ? bank : 'b', registerIndex);

            source.replace(searchOffset, closeParen - searchOffset + 1, replacement);
            searchOffset += strlen(replacement);
        }
    }

    // Rewrites SM 5.1+ "ConstantBuffer<Type> Name : register(bN);" into SM 5.0
    // "cbuffer Name_cbuffer : register(bN) { Type Name; };".
    static void RewriteConstantBufferTemplates(std::string &source)
    {
        constexpr const char *token = "ConstantBuffer<";
        size_t pos = 0;

        while ((pos = source.find(token, pos)) != std::string::npos)
        {
            // Skip occurrences inside #ifdef __spirv__ where there is no ": register(...)".
            size_t closeAngle = source.find('>', pos + strlen(token));
            if (closeAngle == std::string::npos)
                break;

            size_t semicolon = source.find(';', closeAngle);
            if (semicolon == std::string::npos)
                break;

            std::string typeName(TrimView(std::string_view(source.data() + pos + strlen(token), closeAngle - (pos + strlen(token)))));
            std::string_view rest(source.data() + closeAngle + 1, semicolon - (closeAngle + 1));

            size_t colonPos = rest.find(':');
            if (colonPos == std::string_view::npos)
            {
                // Vulkan push_constant declaration inside #ifdef __spirv__; leave untouched
                // because __spirv__ is not defined when compiling for D3D11.
                pos = semicolon + 1;
                continue;
            }

            std::string varName(TrimView(rest.substr(0, colonPos)));
            std::string regBinding(TrimView(rest.substr(colonPos + 1)));

            std::string replacement = "cbuffer " + varName + "_cbuffer : " + regBinding + "\n{\n    " + typeName + " " + varName + ";\n};";
            source.replace(pos, semicolon - pos + 1, replacement);
            pos += replacement.size();
        }
    }

    static std::string BuildD3D11ShaderCommonBlock()
    {
        std::string out;
        out.reserve(8192);

        for (uint32_t i = 0; i < 16; i++)
        {
            char line[96];
            snprintf(line, sizeof(line), "Texture2D<float4> g_D3D11Tex2D_%u : register(t%u);\n", i, i);
            out += line;
        }
        for (uint32_t i = 0; i < 16; i++)
        {
            char line[96];
            snprintf(line, sizeof(line), "Texture3D<float4> g_D3D11Tex3D_%u : register(t%u);\n", i, 16 + i);
            out += line;
        }
        for (uint32_t i = 0; i < 16; i++)
        {
            char line[96];
            snprintf(line, sizeof(line), "TextureCube<float4> g_D3D11TexCube_%u : register(t%u);\n", i, 32 + i);
            out += line;
        }
        for (uint32_t i = 0; i < 16; i++)
        {
            char line[96];
            snprintf(line, sizeof(line), "SamplerState g_D3D11Sampler_%u : register(s%u);\n", i, i);
            out += line;
        }

        out += R"HLSL(
#define D3D11_CAT_(a, b) a##b
#define D3D11_CAT(a, b) D3D11_CAT_(a, b)
#define D3D11_TEX2D(idx) D3D11_CAT(g_D3D11Tex2D_, idx)
#define D3D11_TEX3D(idx) D3D11_CAT(g_D3D11Tex3D_, idx)
#define D3D11_TEXCUBE(idx) D3D11_CAT(g_D3D11TexCube_, idx)
#define D3D11_SAMPLER(idx) D3D11_CAT(g_D3D11Sampler_, idx)

#ifdef D3D11_NO_GRADIENTS
#define D3D11_SAMPLE(tex, samp, coord) (tex).SampleLevel(samp, coord, 0.0)
#else
#define D3D11_SAMPLE(tex, samp, coord) (tex).Sample(samp, coord)
#endif

uint2 getTexture2DDimensions(Texture2D<float4> tex)
{
    uint2 dimensions;
    tex.GetDimensions(dimensions.x, dimensions.y);
    return dimensions;
}

float4 d3d11_tfetch2D(Texture2D<float4> tex, SamplerState samp, float2 texCoord, float2 offset)
{
    return D3D11_SAMPLE(tex, samp, texCoord + offset / float2(getTexture2DDimensions(tex)));
}

float2 d3d11_getWeights2D(Texture2D<float4> tex, float2 texCoord, float2 offset)
{
    return select(isnan(texCoord), float2(0.0, 0.0), frac(texCoord * float2(getTexture2DDimensions(tex)) + offset - 0.5));
}

float w0(float a)
{
    return (1.0f / 6.0f) * (a * (a * (-a + 3.0f) - 3.0f) + 1.0f);
}

float w1(float a)
{
    return (1.0f / 6.0f) * (a * a * (3.0f * a - 6.0f) + 4.0f);
}

float w2(float a)
{
    return (1.0f / 6.0f) * (a * (a * (-3.0f * a + 3.0f) + 3.0f) + 1.0f);
}

float w3(float a)
{
    return (1.0f / 6.0f) * (a * a * a);
}

float g0(float a)
{
    return w0(a) + w1(a);
}

float g1(float a)
{
    return w2(a) + w3(a);
}

float h0(float a)
{
    return -1.0f + w1(a) / (w0(a) + w1(a)) + 0.5f;
}

float h1(float a)
{
    return 1.0f + w3(a) / (w2(a) + w3(a)) + 0.5f;
}

float4 d3d11_tfetch2DBicubic(Texture2D<float4> tex, SamplerState samp, float2 texCoord, float2 offset)
{
    uint2 dimensions = getTexture2DDimensions(tex);

    float x = texCoord.x * dimensions.x + offset.x;
    float y = texCoord.y * dimensions.y + offset.y;

    x -= 0.5f;
    y -= 0.5f;
    float px = floor(x);
    float py = floor(y);
    float fx = x - px;
    float fy = y - py;

    float g0x = g0(fx);
    float g1x = g1(fx);
    float h0x = h0(fx);
    float h1x = h1(fx);
    float h0y = h0(fy);
    float h1y = h1(fy);

    float4 r =
        g0(fy) * (g0x * D3D11_SAMPLE(tex, samp, float2(px + h0x, py + h0y) / float2(dimensions)) +
            g1x * D3D11_SAMPLE(tex, samp, float2(px + h1x, py + h0y) / float2(dimensions))) +
        g1(fy) * (g0x * D3D11_SAMPLE(tex, samp, float2(px + h0x, py + h1y) / float2(dimensions)) +
            g1x * D3D11_SAMPLE(tex, samp, float2(px + h1x, py + h1y) / float2(dimensions)));

    return r;
}

float4 d3d11_tfetch3D(Texture3D<float4> tex, SamplerState samp, float3 texCoord)
{
    return D3D11_SAMPLE(tex, samp, texCoord);
}

struct CubeMapData
{
    float3 cubeMapDirections[2];
    uint cubeMapIndex;
};

float4 d3d11_tfetchCube(TextureCube<float4> tex, SamplerState samp, float3 texCoord, inout CubeMapData cubeMapData)
{
    float3 dir = (uint(texCoord.z) == 0u) ? cubeMapData.cubeMapDirections[0] : cubeMapData.cubeMapDirections[1];
    return D3D11_SAMPLE(tex, samp, dir);
}

float4 tfetchR11G11B10(uint4 value)
{
    if (g_SpecConstants() & SPEC_CONSTANT_R11G11B10_NORMAL)
    {
        return float4(
            (value.x & 0x00000400 ? -1.0 : 0.0) + ((value.x & 0x3FF) / 1024.0),
            (value.x & 0x00200000 ? -1.0 : 0.0) + (((value.x >> 11) & 0x3FF) / 1024.0),
            (value.x & 0x80000000 ? -1.0 : 0.0) + (((value.x >> 22) & 0x1FF) / 512.0),
            0.0);
    }
    else
    {
        return asfloat(value);
    }
}

float4 tfetchTexcoord(uint swappedTexcoords, float4 value, uint semanticIndex)
{
    return (swappedTexcoords & (1u << semanticIndex)) != 0 ? value.yxwz : value;
}

float4 cube(float4 value, inout CubeMapData cubeMapData)
{
    uint index = cubeMapData.cubeMapIndex;
    if (index == 0u)
        cubeMapData.cubeMapDirections[0] = value.xyz;
    else
        cubeMapData.cubeMapDirections[1] = value.xyz;
    ++cubeMapData.cubeMapIndex;

    return float4(0.0, 0.0, 0.0, index);
}

float4 dst(float4 src0, float4 src1)
{
    float4 dest;
    dest.x = 1.0;
    dest.y = src0.y * src1.y;
    dest.z = src0.z;
    dest.w = src1.w;
    return dest;
}

float4 max4(float4 src0)
{
    return max(max(src0.x, src0.y), max(src0.z, src0.w));
}

float2 d3d11_getPixelCoord(Texture2D<float4> tex, float2 texCoord)
{
    return float2(getTexture2DDimensions(tex)) * texCoord;
}

float computeMipLevel(float2 pixelCoord)
{
#ifdef D3D11_NO_GRADIENTS
    return 0.0;
#else
    float2 dx = ddx(pixelCoord);
    float2 dy = ddy(pixelCoord);
    float deltaMaxSqr = max(dot(dx, dx), dot(dy, dy));
    return max(0.0, 0.5 * log2(deltaMaxSqr));
#endif
}

#ifdef D3D11_VERTEX_SHADER
static float2 pixelCoord = 0.0;
#endif

#define tfetch2D(resIdx, sampIdx, texCoord, offset) d3d11_tfetch2D(D3D11_TEX2D(resIdx), D3D11_SAMPLER(sampIdx), texCoord, offset)
#define getWeights2D(resIdx, sampIdx, texCoord, offset) d3d11_getWeights2D(D3D11_TEX2D(resIdx), texCoord, offset)
#define tfetch2DBicubic(resIdx, sampIdx, texCoord, offset) d3d11_tfetch2DBicubic(D3D11_TEX2D(resIdx), D3D11_SAMPLER(sampIdx), texCoord, offset)
#define tfetch3D(resIdx, sampIdx, texCoord) d3d11_tfetch3D(D3D11_TEX3D(resIdx), D3D11_SAMPLER(sampIdx), texCoord)
#define tfetchCube(resIdx, sampIdx, texCoord, cubeMapData) d3d11_tfetchCube(D3D11_TEXCUBE(resIdx), D3D11_SAMPLER(sampIdx), texCoord, cubeMapData)
#define getPixelCoord(resIdx, texCoord) d3d11_getPixelCoord(D3D11_TEX2D(resIdx), texCoord)
)HLSL";

        return out;
    }

    // Replaces the SM 6.0 bindless descriptor heap prelude from shader_common.h
    // (whether included via #include or prepended by XenosRecomp) with explicit
    // SM 5.0 global textures/samplers so FXC never sees dynamic resource array
    // indexing or local Texture/Sampler object variables.
    static bool RewriteShaderCommonBlock(std::string &source)
    {
        size_t heapStart = source.find("Texture2D<float4> g_Texture2DDescriptorHeap[]");
        size_t heap3D = source.find("Texture3D<float4> g_Texture3DDescriptorHeap[]");
        if (heapStart == std::string::npos || heap3D == std::string::npos)
            return false;

        size_t mipFunc = source.find("float computeMipLevel(float2 pixelCoord)", heap3D);
        if (mipFunc == std::string::npos)
            return false;

        size_t openBrace = source.find('{', mipFunc);
        if (openBrace == std::string::npos)
            return false;

        int depth = 1;
        size_t pos = openBrace + 1;
        while (pos < source.size() && depth > 0)
        {
            if (source[pos] == '{')
                depth++;
            else if (source[pos] == '}')
                depth--;
            pos++;
        }

        if (depth != 0)
            return false;

        static const std::string replacement = BuildD3D11ShaderCommonBlock();
        source.replace(heapStart, pos - heapStart, replacement);
        return true;
    }

    static void ReplaceAll(std::string &str, std::string_view from, std::string_view to)
    {
        if (from.empty())
            return;

        size_t pos = 0;
        while ((pos = str.find(from, pos)) != std::string::npos)
        {
            str.replace(pos, from.size(), to);
            pos += to.size();
        }
    }

    // Rewrites standalone descriptor heap declarations in built-in shaders that
    // do not include shader_common.h (copy_*, resolve_msaa_*, imgui_*).
    static void RewriteBuiltinDescriptorHeaps(std::string &source)
    {
        bool hasImGuiSamplerHeap = source.find("SamplerState g_SamplerDescriptorHeap[]") != std::string::npos;

        if (hasImGuiSamplerHeap)
        {
            size_t texDecl = source.find("Texture2D<float4> g_Texture2DDescriptorHeap[]");
            if (texDecl != std::string::npos)
            {
                size_t semi = source.find(';', texDecl);
                if (semi != std::string::npos)
                {
                    const char *imguiTexReplacement =
                        "Texture2D<float4> g_D3D11Tex2D_0 : register(t0);\n"
                        "Texture2D<float4> g_D3D11Tex2D_1 : register(t1);\n"
                        "#define D3D11_CAT_(a, b) a##b\n"
                        "#define D3D11_CAT(a, b) D3D11_CAT_(a, b)\n"
                        "#define D3D11_TEX2D(idx) D3D11_CAT(g_D3D11Tex2D_, idx)\n"
                        "#define D3D11_SAMPLER(idx) D3D11_CAT(g_D3D11Sampler_, idx)";
                    source.replace(texDecl, semi - texDecl + 1, imguiTexReplacement);
                }
            }

            size_t sampDecl = source.find("SamplerState g_SamplerDescriptorHeap[]");
            if (sampDecl != std::string::npos)
            {
                size_t semi = source.find(';', sampDecl);
                if (semi != std::string::npos)
                    source.replace(sampDecl, semi - sampDecl + 1, "SamplerState g_D3D11Sampler_0 : register(s0);");
            }

            return;
        }

        // Single-slot copy/resolve shaders always sample from slot 0 (t0) on D3D11.
        for (const char *heapToken : { "g_Texture2DDescriptorHeap[]", "g_Texture2DMSDescriptorHeap[]" })
        {
            size_t tokPos = source.find(heapToken);
            if (tokPos == std::string::npos)
                continue;

            size_t lineStart = source.rfind('\n', tokPos);
            lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
            size_t semi = source.find(';', tokPos);
            if (semi == std::string::npos)
                continue;

            bool isMs = std::string_view(heapToken).find("2DMS") != std::string_view::npos;
            const char *singleName = isMs ? "g_D3D11SingleTex2DMS" : "g_D3D11SingleTex2D";

            std::string decl(source.data() + lineStart, semi - lineStart + 1);
            ReplaceAll(decl, heapToken, singleName);
            source.replace(lineStart, semi - lineStart + 1, decl);

            std::string indexedExpr = std::string(heapToken, strlen(heapToken) - 2) + "[g_PushConstants.ResourceDescriptorIndex]";
            ReplaceAll(source, indexedExpr, singleName);
        }
    }

    // Rewrites descriptor-index fields inside "cbuffer SharedConstants : register(b2)"
    // that carry explicit packoffset(c<0..15>.<xyzw>) into literal unit-index #defines
    // so token-pasting resolves them to static D3D11 texture/sampler registers.
    static void RewriteSharedConstantsDescriptorIndices(std::string &source, bool hadShaderCommon)
    {
        size_t cbufPos = 0;
        while ((cbufPos = source.find("cbuffer SharedConstants", cbufPos)) != std::string::npos)
        {
            size_t openBrace = source.find('{', cbufPos);
            if (openBrace == std::string::npos)
                break;

            size_t closeBrace = source.find("};", openBrace);
            if (closeBrace == std::string::npos)
                break;

            std::string body = source.substr(openBrace + 1, closeBrace - (openBrace + 1));
            std::string keptBody;
            std::string unitDefines;

            size_t lineStart = 0;
            bool hasRemainingField = false;

            while (lineStart < body.size())
            {
                size_t lineEnd = body.find('\n', lineStart);
                if (lineEnd == std::string::npos)
                    lineEnd = body.size();

                std::string_view rawLine(body.data() + lineStart, lineEnd - lineStart);
                std::string_view trimmed = TrimView(rawLine);

                bool convertedToMacro = false;
                if (trimmed.starts_with("uint "))
                {
                    size_t packPos = trimmed.find("packoffset(c");
                    if (packPos != std::string_view::npos)
                    {
                        size_t colonPos = trimmed.find(':');
                        size_t regStart = packPos + strlen("packoffset(c");
                        size_t regEnd = regStart;
                        uint32_t regIndex = 0;
                        while (regEnd < trimmed.size() && isdigit(static_cast<unsigned char>(trimmed[regEnd])))
                        {
                            regIndex = regIndex * 10 + uint32_t(trimmed[regEnd] - '0');
                            regEnd++;
                        }

                        if (colonPos != std::string_view::npos && regEnd > regStart && regIndex < 16 &&
                            regEnd + 1 < trimmed.size() && trimmed[regEnd] == '.')
                        {
                            char compChar = trimmed[regEnd + 1];
                            uint32_t compIndex = 0;
                            bool validComp = true;
                            switch (compChar)
                            {
                            case 'x': compIndex = 0; break;
                            case 'y': compIndex = 1; break;
                            case 'z': compIndex = 2; break;
                            case 'w': compIndex = 3; break;
                            default: validComp = false; break;
                            }

                            if (validComp)
                            {
                                std::string fieldName(TrimView(trimmed.substr(strlen("uint "), colonPos - strlen("uint "))));
                                uint32_t unit = (regIndex % 4u) * 4u + compIndex;
                                char macroLine[160];
                                snprintf(macroLine, sizeof(macroLine), "#define %s %u\n", fieldName.c_str(), unit);
                                unitDefines += macroLine;
                                convertedToMacro = true;
                            }
                        }
                    }
                }

                if (!convertedToMacro)
                {
                    if (!trimmed.empty() && !trimmed.starts_with("//"))
                        hasRemainingField = true;
                    keptBody.append(rawLine.data(), rawLine.size());
                    keptBody += '\n';
                }

                lineStart = lineEnd + 1;
            }

            if (!hasRemainingField)
                keptBody += "    uint _d3d11_shared_pad : packoffset(c16.x);\n";

            std::string header = source.substr(cbufPos, openBrace - cbufPos + 1) + "\n";
            std::string rebuilt = header + keptBody + "};\n" + unitDefines;

            if (hadShaderCommon)
            {
                for (uint32_t u = 0; u < 16; u++)
                {
                    char fallback[384];
                    snprintf(fallback, sizeof(fallback),
                        "#ifndef s%u_Texture2DDescriptorIndex\n#define s%u_Texture2DDescriptorIndex %u\n#endif\n"
                        "#ifndef s%u_Texture3DDescriptorIndex\n#define s%u_Texture3DDescriptorIndex %u\n#endif\n"
                        "#ifndef s%u_TextureCubeDescriptorIndex\n#define s%u_TextureCubeDescriptorIndex %u\n#endif\n"
                        "#ifndef s%u_SamplerDescriptorIndex\n#define s%u_SamplerDescriptorIndex %u\n#endif\n",
                        u, u, u, u, u, u, u, u, u, u, u, u);
                    rebuilt += fallback;
                }
            }

            source.replace(cbufPos, closeBrace + 2 - cbufPos, rebuilt);
            cbufPos += rebuilt.size();
        }
    }

    // Rewrites local Texture2D/SamplerState alias variables in built-in pixel
    // shaders (e.g. "Texture2D<float4> texture = g_Texture2DDescriptorHeap[...];")
    // into macro aliases to the global SM 5.0 resource registers.
    static void RewriteLocalResourceAliases(std::string &source)
    {
        std::vector<std::string> undefNames;
        std::string out;
        out.reserve(source.size() + 256);

        size_t lineStart = 0;
        while (lineStart < source.size())
        {
            size_t lineEnd = source.find('\n', lineStart);
            if (lineEnd == std::string::npos)
                lineEnd = source.size();

            std::string_view rawLine(source.data() + lineStart, lineEnd - lineStart);
            std::string_view trimmed = TrimView(rawLine);

            bool rewritten = false;

            if (trimmed.starts_with("Texture2D<") && trimmed.find("g_Texture2DDescriptorHeap[") != std::string_view::npos)
            {
                size_t closeAngle = trimmed.find('>');
                size_t eqPos = (closeAngle != std::string_view::npos) ? trimmed.find('=', closeAngle) : std::string_view::npos;
                size_t openBracket = (eqPos != std::string_view::npos) ? trimmed.find('[', eqPos) : std::string_view::npos;
                size_t closeBracket = (openBracket != std::string_view::npos) ? trimmed.rfind(']') : std::string_view::npos;

                if (closeBracket != std::string_view::npos && closeBracket > openBracket)
                {
                    std::string varName(TrimView(trimmed.substr(closeAngle + 1, eqPos - (closeAngle + 1))));
                    std::string expr(TrimView(trimmed.substr(openBracket + 1, closeBracket - (openBracket + 1))));

                    std::string target;
                    if (expr.find("Texture2DDescriptorIndex") != std::string::npos && expr.find("g_PushConstants.") != std::string::npos)
                        target = "g_D3D11Tex2D_1";
                    else if (expr == "g_TextureDescriptorIndex")
                        target = "g_D3D11Tex2D_0";
                    else
                        target = "D3D11_TEX2D(" + expr + ")";

                    out += "#define " + varName + " " + target + "\n";
                    undefNames.push_back(std::move(varName));
                    rewritten = true;
                }
            }
            else if (trimmed.starts_with("SamplerState ") && trimmed.find("g_SamplerDescriptorHeap[") != std::string_view::npos)
            {
                size_t eqPos = trimmed.find('=');
                size_t openBracket = (eqPos != std::string_view::npos) ? trimmed.find('[', eqPos) : std::string_view::npos;
                size_t closeBracket = (openBracket != std::string_view::npos) ? trimmed.rfind(']') : std::string_view::npos;

                if (closeBracket != std::string_view::npos && closeBracket > openBracket)
                {
                    std::string varName(TrimView(trimmed.substr(strlen("SamplerState "), eqPos - strlen("SamplerState "))));
                    std::string expr(TrimView(trimmed.substr(openBracket + 1, closeBracket - (openBracket + 1))));

                    out += "#define " + varName + " D3D11_SAMPLER(" + expr + ")\n";
                    undefNames.push_back(std::move(varName));
                    rewritten = true;
                }
            }

            if (!rewritten)
            {
                out.append(rawLine.data(), rawLine.size());
                out += '\n';
            }

            lineStart = lineEnd + 1;
        }

        for (const std::string &name : undefNames)
            out += "#undef " + name + "\n";

        source.swap(out);

        // Rewrite any remaining direct g_SamplerDescriptorHeap[expr] expressions (e.g. imgui_ps).
        constexpr const char *sampHeap = "g_SamplerDescriptorHeap[";
        size_t pos = 0;
        while ((pos = source.find(sampHeap, pos)) != std::string::npos)
        {
            size_t exprStart = pos + strlen(sampHeap);
            size_t closeBracket = source.find(']', exprStart);
            if (closeBracket == std::string::npos)
                break;

            std::string expr(TrimView(std::string_view(source.data() + exprStart, closeBracket - exprStart)));
            std::string repl = "D3D11_SAMPLER(" + expr + ")";
            source.replace(pos, closeBracket - pos + 1, repl);
            pos += repl.size();
        }
    }

    // Rewrites 64-bit integer literal suffixes (e.g. "1ull") to 32-bit "u" for SM 5.0.
    static void Rewrite64BitIntegerLiterals(std::string &source)
    {
        for (size_t i = 0; i + 3 < source.size(); i++)
        {
            if (isdigit(static_cast<unsigned char>(source[i])))
            {
                size_t numStart = i;
                if (numStart > 0 && (isalnum(static_cast<unsigned char>(source[numStart - 1])) || source[numStart - 1] == '_'))
                    continue;

                size_t j = i;
                while (j < source.size() && (isxdigit(static_cast<unsigned char>(source[j])) || (j == i + 1 && (source[j] == 'x' || source[j] == 'X'))))
                    j++;

                if (j + 3 <= source.size() &&
                    (source[j] == 'u' || source[j] == 'U') &&
                    (source[j + 1] == 'l' || source[j + 1] == 'L') &&
                    (source[j + 2] == 'l' || source[j + 2] == 'L') &&
                    (j + 3 == source.size() || (!isalnum(static_cast<unsigned char>(source[j + 3])) && source[j + 3] != '_')))
                {
                    source.erase(j + 1, 2);
                }

                i = j;
            }
        }
    }

    std::string D3D11PreprocessHlsl(const void *source, size_t size, uint32_t specConstants,
        const D3D11ShaderIncludeLookup &lookup)
    {
        std::unordered_set<std::string> expandedIncludes;
        std::string result;

        ExpandIncludes(std::string(reinterpret_cast<const char *>(source), size), lookup, expandedIncludes, result);

        // Strip [[vk::...]] attributes before parsing declarations.
        StripBracketAttributes(result);

        // The DXC path links g_SpecConstants() from a library; D3D11 bakes it.
        size_t specConstantDeclaration = result.find("uint g_SpecConstants();");
        if (specConstantDeclaration != std::string::npos)
        {
            char replacement[64];
            snprintf(replacement, sizeof(replacement), "#define g_SpecConstants() (%uu)", specConstants);
            result.replace(specConstantDeclaration, strlen("uint g_SpecConstants();"), replacement);
        }

        bool hadShaderCommon = RewriteShaderCommonBlock(result);

        FlattenRegisterSpaces(result);

        // Texture2DMS sample count template parameters are optional in SM 5.0;
        // preserve the closing '>' when stripping ', SAMPLE_COUNT'.
        ReplaceAll(result, ", SAMPLE_COUNT>", ">");
        ReplaceAll(result, ", SAMPLE_COUNT >", ">");

        // DEFINE_SHARED_CONSTANTS() already ends with a trailing semicolon;
        // avoid emitting an empty ';' member declaration inside cbuffer blocks.
        ReplaceAll(result, "DEFINE_SHARED_CONSTANTS();", "DEFINE_SHARED_CONSTANTS()");

        RewriteConstantBufferTemplates(result);
        RewriteBuiltinDescriptorHeaps(result);
        RewriteSharedConstantsDescriptorIndices(result, hadShaderCommon);
        RewriteLocalResourceAliases(result);
        Rewrite64BitIntegerLiterals(result);

        // Annotate XenosRecomp state-machine loops so FXC does not try to unroll while(true).
        ReplaceAll(result, "\twhile (true)", "\t[loop] while (true)");

        // Shader Model 6 function attributes (as emitted by DXC for library
        // compilation) are rejected by D3DCompile; D3D11 gets the stage from
        // the profile instead.
        for (const char *attribute : { "[shader(\"vertex\")] ", "[shader(\"vertex\")]",
                                       "[shader(\"pixel\")] ", "[shader(\"pixel\")]",
                                       "[shader(\"geometry\")] ", "[shader(\"geometry\")]" })
        {
            ReplaceAll(result, attribute, "");
        }

        // HLSL 2021 / SM 6.0 intrinsics (select/or/and) and min16 spellings are
        // mapped to SM 5.0 equivalents. Also supply a non-gradient fwidth()
        // fallback when compiling vertex shaders or divergent pixel shaders.
        std::string defines =
            "#ifndef UNLEASHED_RECOMP\n"
            "#define UNLEASHED_RECOMP 1\n"
            "#endif\n"
            "#define select(cond, a, b) ((cond) ? (a) : (b))\n"
            "#define or(a, b) ((a) || (b))\n"
            "#define and(a, b) ((a) && (b))\n"
            "#ifdef D3D11_NO_GRADIENTS\n"
            "#define fwidth(x) ((x) * 0.0 + 1e-4)\n"
            "#endif\n"
            "#define min16float float\n"
            "#define min16float2 float2\n"
            "#define min16float3 float3\n"
            "#define min16float4 float4\n"
            "#define min16uint uint\n";

        result.insert(0, defines);

        return result;
    }

#if defined(_WIN32)
    bool D3D11CompileHlsl(const std::string &source, const char *entryPointName, const char *profile,
        Microsoft::WRL::ComPtr<ID3DBlob> &outBlob, std::string *outErrors)
    {
        bool isVertexShader = profile != nullptr && strncmp(profile, "vs_", 3) == 0;

        const D3D_SHADER_MACRO vsDefines[] =
        {
            { "UNLEASHED_RECOMP", "1" },
            { "D3D11_VERTEX_SHADER", "1" },
            { "D3D11_NO_GRADIENTS", "1" },
            { nullptr, nullptr }
        };

        const D3D_SHADER_MACRO psDefines[] =
        {
            { "UNLEASHED_RECOMP", "1" },
            { nullptr, nullptr }
        };

        const D3D_SHADER_MACRO psNoGradientDefines[] =
        {
            { "UNLEASHED_RECOMP", "1" },
            { "D3D11_NO_GRADIENTS", "1" },
            { nullptr, nullptr }
        };

        Microsoft::WRL::ComPtr<ID3DBlob> errors;

        HRESULT hr = D3DCompile(
            source.data(),
            source.size(),
            "UnleashedRecompD3D11",
            isVertexShader ? vsDefines : psDefines,
            nullptr,
            entryPointName,
            profile,
            D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0,
            outBlob.GetAddressOf(),
            errors.GetAddressOf());

        // Fallback for guest pixel shaders with texture fetches / derivatives inside
        // divergent loops or state-machine control flow (FXC errors X3595 / X3511 / X4014).
        if (FAILED(hr) && !isVertexShader)
        {
            std::string fallbackSource = source;
            ReplaceAll(fallbackSource, "[unroll] ", "");
            ReplaceAll(fallbackSource, "[unroll]", "");

            errors.Reset();
            hr = D3DCompile(
                fallbackSource.data(),
                fallbackSource.size(),
                "UnleashedRecompD3D11",
                psNoGradientDefines,
                nullptr,
                entryPointName,
                profile,
                D3DCOMPILE_OPTIMIZATION_LEVEL3,
                0,
                outBlob.GetAddressOf(),
                errors.GetAddressOf());
        }

        if (outErrors != nullptr && errors != nullptr)
            outErrors->assign(reinterpret_cast<const char *>(errors->GetBufferPointer()), errors->GetBufferSize());

        return SUCCEEDED(hr) && outBlob != nullptr;
    }

    bool D3D11CompileShader(const void *source, size_t size, const char *entryPointName, const char *profile,
        uint32_t specConstants, Microsoft::WRL::ComPtr<ID3DBlob> &outBlob, std::string *outErrors)
    {
        std::string preprocessed = D3D11PreprocessHlsl(source, size, specConstants);
        return D3D11CompileHlsl(preprocessed, entryPointName, profile, outBlob, outErrors);
    }
#endif
}

#endif // _WIN32 || UNLEASHED_RECOMP_D3D11_PREPROCESS_HOST_TEST
