//
// d3d11_shader_compiler.cpp
//
// See d3d11_shader_compiler.h for an overview of the feature replacements.
//

#if defined(_WIN32)

#include "d3d11_shader_compiler.h"

#include <d3dcompiler.h>

#include <cctype>
#include <mutex>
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

            // Trim leading whitespace to recognize preprocessor directives.
            size_t first = line.find_first_not_of(" \t\r");
            std::string_view directive = (first == std::string_view::npos) ? std::string_view() : line.substr(first);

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
            sprintf_s(replacement, "register(%c%u)", bank != 0 ? bank : 'b', registerIndex);

            source.replace(searchOffset, closeParen - searchOffset + 1, replacement);
            searchOffset += strlen(replacement);
        }
    }

    // Binds the unbounded descriptor heap arrays ("Name[] : register(...)") to
    // the 16 slots the D3D11 backend actually binds per register window.
    static void BoundDescriptorHeapArrays(std::string &source, uint32_t bound)
    {
        constexpr const char *token = "[]";
        size_t searchOffset = 0;

        while ((searchOffset = source.find(token, searchOffset)) != std::string::npos)
        {
            // Only rewrite array declarations followed by a semantic (": register"),
            // never expressions or array types in function parameters.
            size_t lookahead = searchOffset + 2;
            while (lookahead < source.size() && isspace(static_cast<unsigned char>(source[lookahead])))
                lookahead++;

            if (lookahead < source.size() && source[lookahead] == ':')
            {
                char replacement[16];
                sprintf_s(replacement, "[%u]", bound);
                source.replace(searchOffset, 2, replacement);
                searchOffset += strlen(replacement);
            }
            else
            {
                searchOffset += 2;
            }
        }
    }

    std::string D3D11PreprocessHlsl(const void *source, size_t size, uint32_t specConstants,
        const D3D11ShaderIncludeLookup &lookup)
    {
        std::unordered_set<std::string> expandedIncludes;
        std::string result;

        ExpandIncludes(std::string(reinterpret_cast<const char *>(source), size), lookup, expandedIncludes, result);

        // [[vk::push_constant]] and friends are Vulkan-only attributes.
        for (const char *attribute : { "[[vk::push_constant]] ", "[[vk::push_constant]]", "[[vk::constant_id(0)]] ", "[[vk::constant_id(0)]]" })
        {
            size_t offset;
            while ((offset = result.find(attribute)) != std::string::npos)
                result.erase(offset, strlen(attribute));
        }

        // The DXC path links g_SpecConstants() from a library; D3D11 bakes it.
        size_t specConstantDeclaration = result.find("uint g_SpecConstants();");
        if (specConstantDeclaration != std::string::npos)
        {
            char replacement[64];
            sprintf_s(replacement, "#define g_SpecConstants() (%uu)", specConstants);
            result.replace(specConstantDeclaration, strlen("uint g_SpecConstants();"), replacement);
        }

        FlattenRegisterSpaces(result);
        BoundDescriptorHeapArrays(result, 16);

        // Shader Model 6 function attributes (as emitted by DXC for library
        // compilation) are rejected by D3DCompile; D3D11 gets the stage from
        // the profile instead.
        for (const char *attribute : { "[shader(\"vertex\")] ", "[shader(\"vertex\")]",
                                       "[shader(\"pixel\")] ", "[shader(\"pixel\")]",
                                       "[shader(\"geometry\")] ", "[shader(\"geometry\")]" })
        {
            size_t offset;
            while ((offset = result.find(attribute)) != std::string::npos)
                result.erase(offset, strlen(attribute));
        }

        // Texture2DMS sample count template parameters are SM6 syntax; D3D11
        // infers the sample count from the bound resource.
        {
            size_t offset;
            while ((offset = result.find(", SAMPLE_COUNT>")) != std::string::npos)
                result.erase(offset, strlen(", SAMPLE_COUNT>"));

            while ((offset = result.find(", SAMPLE_COUNT >")) != std::string::npos)
                result.erase(offset, strlen(", SAMPLE_COUNT >"));
        }

        // select() is a Shader Model 6 intrinsic; emulate it with a ternary.
        // The define has to precede the first use, which happens inside the
        // shader prelude (getWeights2D), so it is prepended rather than
        // appended. min16float/min16uint are also SM6-only spellings.
        std::string defines =
            "#define select(cond, a, b) ((cond) ? (a) : (b))\n"
            "#define min16float float\n"
            "#define min16float2 float2\n"
            "#define min16float3 float3\n"
            "#define min16float4 float4\n"
            "#define min16uint uint\n";

        result.insert(0, defines);

        return result;
    }

    bool D3D11CompileHlsl(const std::string &source, const char *entryPointName, const char *profile,
        Microsoft::WRL::ComPtr<ID3DBlob> &outBlob, std::string *outErrors)
    {
        Microsoft::WRL::ComPtr<ID3DBlob> errors;

        HRESULT hr = D3DCompile(
            source.data(),
            source.size(),
            "UnleashedRecompD3D11",
            nullptr,
            nullptr,
            entryPointName,
            profile,
            D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_WARNINGS_ARE_ERRORS,
            0,
            outBlob.GetAddressOf(),
            errors.GetAddressOf());

        if (FAILED(hr))
        {
            // Retry without warnings-as-errors for the more exotic guest shaders.
            hr = D3DCompile(
                source.data(),
                source.size(),
                "UnleashedRecompD3D11",
                nullptr,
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
}

#endif // _WIN32
